#ifndef FHIMAGEFILTERS_H
#define FHIMAGEFILTERS_H
/*
 * Image processing on maps, without outside libraries (in the spirit of the functions of OpenCV):
 *  - smoothing: box, Gaussian, median, bilateral, guided filter, anisotropic diffusion (Perona-Malik), non-local means
 *    (one map or several bands at once, as fastNlMeansDenoisingColored)
 *  - morphology: dilate, erode, open, close, gradient, top hat, black hat (a disk or a square)
 *  - edges: Sobel, Scharr, Prewitt, Laplacian, Canny; detection as shapes: edge lines, straight lines (Hough), circles
 *    (Hough gradient method), boxes (rotated rectangles of objects), each with a sensitivity
 *  - filling gaps (inpainting): sweeps in 8 directions, harmonic, biharmonic, fast marching (Telea), GDAL, and the
 *    sweeping fill of FastFlood (MapDataFill)
 *  - shape from shading, noise for tests
 *  - segmentation: superpixels (SLIC), watershed, graph based (Felzenszwalb), flood fill; the spectral angle mapper
 * Missing values are NaN inside (a Grid is one block of floats, rows after each other); filters skip them and keep
 * them missing. Work is split over the rows on all cores; the inner loops run over contiguous memory without branches
 * so that the compiler vectorizes them (SIMD).
 */
#include <vector>
#include <cmath>
#include <algorithm>
#include <numeric>
#include <queue>
#include <random>
#include <atomic>
#include <thread>
#include <functional>
#include <limits>
#include <tuple>
#include <unordered_map>
#include "fhgisutil.h"

#if defined(__GNUC__) || defined(__clang__)
#define FHF_VEC _Pragma("GCC ivdep")
#elif defined(_MSC_VER)
#define FHF_VEC __pragma(loop(ivdep))
#else
#define FHF_VEC
#endif

namespace fhfilt
{

const float NaNf = std::numeric_limits<float>::quiet_NaN();
const double PI = 3.14159265358979323846;

// a raster as one block of floats (missing: NaN)
struct Grid
{
    int w = 0, h = 0;
    std::vector<float> v;
    Grid() {}
    Grid(int W, int H, float f = 0.0f) : w(W), h(H), v((size_t)(W) * H,f) {}
    float * Row(int r) { return v.data() + (size_t)(r) * w; }
    const float * Row(int r) const { return v.data() + (size_t)(r) * w; }
    float & At(int r, int c) { return v[(size_t)(r) * w + c]; }
    float At(int r, int c) const { return v[(size_t)(r) * w + c]; }
    // the value at a cell, the nearest cell inside for one outside
    float Clamped(int r, int c) const { r = std::clamp(r,0,h - 1); c = std::clamp(c,0,w - 1); return v[(size_t)(r) * w + c]; }
    size_t N() const { return v.size(); }
};

inline Grid FromMap(const GeoMapf * m)
{
    Grid g(m->nrCols(),m->nrRows());
    for(int r = 0; r < g.h; r++)
    {
        float * o = g.Row(r);
        for(int c = 0; c < g.w; c++) { float x = m->data[r][c]; o[c] = fhgis::IsMV(x)? NaNf : x; }
    }
    return g;
}
inline GeoMapf * ToMap(const Grid & g, const GeoMapf * like)
{
    GeoMapf * m = fhgis::NewMV(like);
    for(int r = 0; r < g.h; r++)
    {
        const float * i = g.Row(r);
        for(int c = 0; c < g.w; c++) if(!std::isnan(i[c])) m->data[r][c] = i[c];
    }
    return m;
}
// missing where the input is missing
inline void KeepMissing(Grid & out, const Grid & in)
{
    for(size_t i = 0; i < out.N(); i++) if(std::isnan(in.v[i])) out.v[i] = NaNf;
}

inline void Rows(int h, const std::function<void(int)> & f) { fhgis::ParallelRows(h,f); }

// the cell size in meters (east, north)
inline double CellX(const GeoMapf * m) { double dx = 1, dy = 1; fhgis::CellMeters(m,dx,dy); return dx; }
inline double CellY(const GeoMapf * m) { double dx = 1, dy = 1; fhgis::CellMeters(m,dx,dy); return dy; }

// the noise of an image (Immerkaer 1996): the response to a 3 x 3 mask that removes all smooth variation; the median
// of the response (not the mean) so that edges and lines do not count as noise
inline double NoiseSigma(const Grid & g)
{
    std::vector<float> a;
    a.reserve(g.N());
    for(int r = 1; r < g.h - 1; r++) for(int c = 1; c < g.w - 1; c++)
    {
        double x = g.At(r-1,c-1) - 2 * g.At(r-1,c) + g.At(r-1,c+1) - 2 * g.At(r,c-1) + 4 * g.At(r,c) - 2 * g.At(r,c+1) + g.At(r+1,c-1) - 2 * g.At(r+1,c) + g.At(r+1,c+1);
        if(std::isnan(x)) continue;
        a.push_back((float)(std::fabs(x)));
    }
    if(a.empty()) return 0.0;
    std::nth_element(a.begin(),a.begin() + a.size() / 2,a.end());
    return 1.4826 * a[a.size() / 2] / 6.0;
}
inline double Quantile(std::vector<float> v, double q)
{
    v.erase(std::remove_if(v.begin(),v.end(),[](float x){ return std::isnan(x); }),v.end());
    if(v.empty()) return 0.0;
    size_t k = std::min(v.size() - 1,(size_t)(std::clamp(q,0.0,1.0) * (v.size() - 1)));
    std::nth_element(v.begin(),v.begin() + k,v.end());
    return v[k];
}

// --- smoothing -------------------------------------------------------------------------------------------------------

// the mean in a window of (2 rx + 1) x (2 ry + 1) cells over the cells with a value (running sums: the same cost for
// any window); weights: an optional weight per cell
inline Grid BoxMean(const Grid & g, int rx, int ry, const Grid * weights = nullptr)
{
    int w = g.w, h = g.h;
    //rows: running sums of value and weight
    std::vector<double> sv((size_t)(w) * h), sw((size_t)(w) * h);
    Rows(h,[&](int r)
    {
        const float * in = g.Row(r);
        const float * wt = weights? weights->Row(r) : nullptr;
        std::vector<double> pv(w + 1,0.0), pw(w + 1,0.0);
        for(int c = 0; c < w; c++)
        {
            float x = in[c];
            double ww = std::isnan(x)? 0.0 : (wt? wt[c] : 1.0);
            pv[c+1] = pv[c] + (std::isnan(x)? 0.0 : ww * x);
            pw[c+1] = pw[c] + ww;
        }
        double * ov = sv.data() + (size_t)(r) * w, * ow = sw.data() + (size_t)(r) * w;
        for(int c = 0; c < w; c++)
        {
            int a = std::max(0,c - rx), b = std::min(w,c + rx + 1);
            ov[c] = pv[b] - pv[a];
            ow[c] = pw[b] - pw[a];
        }
    });
    //columns: prefix sums over the rows (vectorized over the columns)
    std::vector<double> qv((size_t)(w) * (h + 1),0.0), qw((size_t)(w) * (h + 1),0.0);
    for(int r = 0; r < h; r++)
    {
        const double * a = qv.data() + (size_t)(r) * w, * aw = qw.data() + (size_t)(r) * w;
        double * b = qv.data() + (size_t)(r + 1) * w, * bw = qw.data() + (size_t)(r + 1) * w;
        const double * s = sv.data() + (size_t)(r) * w, * s2 = sw.data() + (size_t)(r) * w;
        FHF_VEC for(int c = 0; c < w; c++) { b[c] = a[c] + s[c]; bw[c] = aw[c] + s2[c]; }
    }
    Grid out(w,h,NaNf);
    Rows(h,[&](int r)
    {
        int a = std::max(0,r - ry), b = std::min(h,r + ry + 1);
        const double * va = qv.data() + (size_t)(a) * w, * vb = qv.data() + (size_t)(b) * w;
        const double * wa = qw.data() + (size_t)(a) * w, * wb = qw.data() + (size_t)(b) * w;
        float * o = out.Row(r);
        for(int c = 0; c < w; c++)
        {
            double ww = wb[c] - wa[c];
            o[c] = ww > 1e-12? (float)((vb[c] - va[c]) / ww) : NaNf;
        }
    });
    return out;
}

inline std::vector<float> GaussKernel(double sigma, int & radius)
{
    radius = std::max(1,(int)(std::ceil(3.0 * sigma)));
    std::vector<float> k(2 * radius + 1);
    for(int i = -radius; i <= radius; i++) k[i + radius] = (float)(std::exp(-0.5 * i * i / (sigma * sigma)));
    return k;
}

// a separable convolution with weights normalized over the cells with a value
inline Grid Separable(const Grid & g, const std::vector<float> & kx, const std::vector<float> & ky)
{
    int w = g.w, h = g.h, rx = (int)(kx.size() / 2), ry = (int)(ky.size() / 2);
    Grid tv(w,h,0.0f), tw(w,h,0.0f);
    Rows(h,[&](int r)
    {
        const float * in = g.Row(r);
        std::vector<float> val(w + 2 * rx,0.0f), wt(w + 2 * rx,0.0f);
        for(int c = 0; c < w; c++) { bool ok = !std::isnan(in[c]); val[c + rx] = ok? in[c] : 0.0f; wt[c + rx] = ok? 1.0f : 0.0f; }
        float * ov = tv.Row(r), * ow = tw.Row(r);
        for(int k = 0; k < (int)(kx.size()); k++)
        {
            float kk = kx[k];
            const float * vv = val.data() + k, * ww = wt.data() + k;
            FHF_VEC for(int c = 0; c < w; c++) { ov[c] += kk * vv[c]; ow[c] += kk * ww[c]; }
        }
    });
    Grid out(w,h,NaNf);
    Rows(h,[&](int r)
    {
        std::vector<float> sv(w,0.0f), sw(w,0.0f);
        for(int k = -ry; k <= ry; k++)
        {
            int rr = r + k;
            if(rr < 0 || rr >= h) continue;
            float kk = ky[k + ry];
            const float * vv = tv.Row(rr), * ww = tw.Row(rr);
            float * a = sv.data(), * b = sw.data();
            FHF_VEC for(int c = 0; c < w; c++) { a[c] += kk * vv[c]; b[c] += kk * ww[c]; }
        }
        float * o = out.Row(r);
        for(int c = 0; c < w; c++) o[c] = sw[c] > 1e-12f? sv[c] / sw[c] : NaNf;
    });
    return out;
}

inline Grid Gaussian(const Grid & g, double sigma_x, double sigma_y)
{
    int rx = 0, ry = 0;
    std::vector<float> kx = GaussKernel(std::max(0.05,sigma_x),rx), ky = GaussKernel(std::max(0.05,sigma_y),ry);
    return Separable(g,kx,ky);
}

// the median of the cells with a value in a square window
inline Grid Median(const Grid & g, int radius)
{
    Grid out(g.w,g.h,NaNf);
    Rows(g.h,[&](int r)
    {
        std::vector<float> buf;
        buf.reserve((size_t)(2 * radius + 1) * (2 * radius + 1));
        for(int c = 0; c < g.w; c++)
        {
            buf.clear();
            for(int rr = std::max(0,r - radius); rr <= std::min(g.h - 1,r + radius); rr++)
            {
                const float * in = g.Row(rr);
                for(int cc = std::max(0,c - radius); cc <= std::min(g.w - 1,c + radius); cc++) if(!std::isnan(in[cc])) buf.push_back(in[cc]);
            }
            if(buf.empty()) continue;
            size_t k = buf.size() / 2;
            std::nth_element(buf.begin(),buf.begin() + k,buf.end());
            float m = buf[k];
            if(buf.size() % 2 == 0) { float lo = *std::max_element(buf.begin(),buf.begin() + k); m = 0.5f * (m + lo); }
            out.At(r,c) = m;
        }
    });
    return out;
}

// the bilateral filter: weights of the distance (sigma_space, cells) and of the difference of the values
// (sigma_range); edges stay sharp
inline Grid Bilateral(const Grid & g, double sigma_space, double sigma_range, int radius = 0)
{
    if(radius <= 0) radius = std::max(1,(int)(std::ceil(2.0 * sigma_space)));
    int n = 2 * radius + 1;
    std::vector<float> ws((size_t)(n) * n);
    for(int dy = -radius; dy <= radius; dy++) for(int dx = -radius; dx <= radius; dx++)
    {
        double d2 = dx * dx + dy * dy;
        ws[(size_t)(dy + radius) * n + dx + radius] = d2 > radius * radius + radius? 0.0f : (float)(std::exp(-0.5 * d2 / (sigma_space * sigma_space)));
    }
    //(the weight of a difference from a table: exp(-d^2 / 2 s^2) in 4096 steps up to 4 s)
    const int bins = 4096;
    std::vector<float> lut(bins + 1);
    double maxd = 4.0 * sigma_range, scale = bins / std::max(1e-30,maxd);
    for(int i = 0; i <= bins; i++) { double d = i / scale; lut[i] = (float)(std::exp(-0.5 * d * d / (sigma_range * sigma_range))); }
    Grid out(g.w,g.h,NaNf);
    Rows(g.h,[&](int r)
    {
        std::vector<float> sv(g.w), sw(g.w);
        const float * ctr = g.Row(r);
        std::fill(sv.begin(),sv.end(),0.0f);
        std::fill(sw.begin(),sw.end(),0.0f);
        for(int dy = -radius; dy <= radius; dy++)
        {
            int rr = r + dy;
            if(rr < 0 || rr >= g.h) continue;
            const float * in = g.Row(rr);
            for(int dx = -radius; dx <= radius; dx++)
            {
                float wsp = ws[(size_t)(dy + radius) * n + dx + radius];
                if(wsp <= 0.0f) continue;
                int c0 = std::max(0,-dx), c1 = std::min(g.w,g.w - dx);
                for(int c = c0; c < c1; c++)
                {
                    float x = in[c + dx], x0 = ctr[c];
                    if(std::isnan(x) || std::isnan(x0)) continue;
                    int bi = (int)(std::fabs(x - x0) * scale);
                    if(bi > bins) continue;
                    float wgt = wsp * lut[bi];
                    sv[c] += wgt * x;
                    sw[c] += wgt;
                }
            }
        }
        float * o = out.Row(r);
        for(int c = 0; c < g.w; c++) o[c] = sw[c] > 0.0f && !std::isnan(ctr[c])? sv[c] / sw[c] : NaNf;
    });
    return out;
}

// the guided filter (He et al. 2013): locally a linear function of the guide; with the image as its own guide it
// smooths and keeps edges, much faster than the bilateral filter (running sums: any radius at the same cost)
inline Grid Guided(const Grid & p, const Grid & I, int radius, double eps)
{
    int w = p.w, h = p.h;
    Grid II(w,h), Ip(w,h);
    for(size_t i = 0; i < p.N(); i++) { II.v[i] = I.v[i] * I.v[i]; Ip.v[i] = I.v[i] * p.v[i]; }
    Grid mI = BoxMean(I,radius,radius), mp = BoxMean(p,radius,radius), mII = BoxMean(II,radius,radius), mIp = BoxMean(Ip,radius,radius);
    Grid a(w,h), b(w,h);
    for(size_t i = 0; i < p.N(); i++)
    {
        double var = mII.v[i] - (double)(mI.v[i]) * mI.v[i], cov = mIp.v[i] - (double)(mI.v[i]) * mp.v[i];
        a.v[i] = (float)(cov / (var + eps));
        b.v[i] = (float)(mp.v[i] - a.v[i] * mI.v[i]);
    }
    Grid ma = BoxMean(a,radius,radius), mb = BoxMean(b,radius,radius);
    Grid out(w,h);
    for(size_t i = 0; i < p.N(); i++) out.v[i] = ma.v[i] * I.v[i] + mb.v[i];
    KeepMissing(out,p);
    return out;
}

// anisotropic diffusion (Perona and Malik 1990): smoothing that stops at edges; kappa: the gradient of an edge
// (0: from the gradients), conduction exp (sharp, wide regions) or quadratic (wide regions first)
inline Grid AnisotropicDiffusion(const Grid & g, int iterations, double kappa, double lambda, bool exponential)
{
    int w = g.w, h = g.h;
    Grid u = g, nu = g;
    if(kappa <= 0)
    {
        //(robust: 1.4826 times the median absolute gradient, Black et al. 1998)
        std::vector<float> gr;
        gr.reserve(g.N());
        for(int r = 0; r < h; r++) for(int c = 0; c + 1 < w; c++) { float d = g.At(r,c+1) - g.At(r,c); if(!std::isnan(d)) gr.push_back(std::fabs(d)); }
        kappa = std::max(1e-6,1.4826 * Quantile(gr,0.5) * 2.0);
    }
    lambda = std::clamp(lambda,0.01,0.25);
    double k2 = kappa * kappa;
    for(int it = 0; it < iterations && fhgis::Tick((double)(it) / iterations); it++)
    {
        Rows(h,[&](int r)
        {
            const float * a = u.Row(r);
            const float * up = u.Row(std::max(0,r - 1)), * dn = u.Row(std::min(h - 1,r + 1));
            float * o = nu.Row(r);
            for(int c = 0; c < w; c++)
            {
                float x = a[c];
                if(std::isnan(x)) { o[c] = x; continue; }
                float nb[4] = {up[c],dn[c],a[std::max(0,c - 1)],a[std::min(w - 1,c + 1)]};
                double flux = 0;
                for(float y : nb)
                {
                    if(std::isnan(y)) continue;
                    double d = y - x, d2 = d * d;
                    double cnd = exponential? std::exp(-d2 / k2) : 1.0 / (1.0 + d2 / k2);
                    flux += cnd * d;
                }
                o[c] = (float)(x + lambda * flux);
            }
        });
        std::swap(u,nu);
    }
    return u;
}

// non-local means (Buades et al. 2005, as OpenCV fastNlMeansDenoising): every cell becomes the weighted mean of
// the cells in a search window whose surrounding patch looks like its own; with several bands the patches are
// compared over all bands (fastNlMeansDenoisingColored). h: the strength (0: from the noise), template and search:
// half widths in cells. Per offset the patch distances of all cells come from running sums (the cost does not
// depend on the patch size); the offsets are divided over the cores.
inline std::vector<Grid> NonLocalMeans(const std::vector<const Grid *> & bands, double h, int tr, int sr)
{
    std::vector<Grid> out;
    if(bands.empty()) return out;
    int w = bands[0]->w, hh = bands[0]->h;
    size_t N = bands[0]->N();
    size_t nb = bands.size();
    double sigma = 0;
    for(const Grid * b : bands) sigma += NoiseSigma(*b);
    sigma /= nb;
    if(h <= 0) h = std::max(1e-6,0.8 * sigma);
    //(missing values: no weight)
    std::vector<std::pair<int,int>> offs;
    for(int dy = -sr; dy <= sr; dy++) for(int dx = -sr; dx <= sr; dx++) offs.push_back({dy,dx});
    unsigned nt = std::max(1u,std::min(std::thread::hardware_concurrency(),(unsigned)(offs.size())));
    //(every thread keeps its own sums: at most about 1 GB of them)
    double per = (double)(N) * 8.0 * (nb + 5);
    nt = std::max(1u,std::min(nt,(unsigned)(std::max(1.0,1e9 / per))));
    std::vector<std::vector<double>> accw(nt,std::vector<double>(N,0.0));
    std::vector<std::vector<std::vector<double>>> accv(nt,std::vector<std::vector<double>>(nb,std::vector<double>(N,0.0)));
    std::atomic<size_t> next{0};
    fhgis::ProgressHook * hook = fhgis::Hook();
    std::atomic<bool> stop{false};
    double inv_h2 = 1.0 / (h * h), s2 = 2.0 * sigma * sigma;
    std::vector<std::thread> th;
    for(unsigned t = 0; t < nt; t++)
    {
        th.emplace_back([&,t]()
        {
            std::vector<double> d2(N), row((size_t)(w) + 1), colsum((size_t)(w) * (hh + 1));
            std::vector<double> box(N);
            while(true)
            {
                size_t k = next.fetch_add(1);
                if(k >= offs.size() || stop) break;
                if(t == 0 && !fhgis::TickWith(hook,(double)(k) / offs.size())) { stop = true; break; }
                int dy = offs[k].first, dx = offs[k].second;
                //the squared differences of the bands at this offset
                for(int r = 0; r < hh; r++)
                {
                    int r2 = std::clamp(r + dy,0,hh - 1);
                    double * o = d2.data() + (size_t)(r) * w;
                    for(int c = 0; c < w; c++)
                    {
                        int c2 = std::clamp(c + dx,0,w - 1);
                        double s = 0;
                        for(size_t b = 0; b < nb; b++)
                        {
                            float a = bands[b]->v[(size_t)(r) * w + c], q = bands[b]->v[(size_t)(r2) * w + c2];
                            s += (std::isnan(a) || std::isnan(q))? 1e30 : (double)(a - q) * (a - q);
                        }
                        o[c] = s / nb;
                    }
                }
                //the mean over the patch (running sums over rows, then prefix sums over the columns)
                for(int r = 0; r < hh; r++)
                {
                    const double * in = d2.data() + (size_t)(r) * w;
                    row[0] = 0;
                    for(int c = 0; c < w; c++) row[c+1] = row[c] + in[c];
                    double * o = box.data() + (size_t)(r) * w;
                    for(int c = 0; c < w; c++) { int a = std::max(0,c - tr), b = std::min(w,c + tr + 1); o[c] = row[b] - row[a]; }
                }
                std::fill(colsum.begin(),colsum.begin() + w,0.0);
                for(int r = 0; r < hh; r++)
                {
                    const double * a = colsum.data() + (size_t)(r) * w, * s = box.data() + (size_t)(r) * w;
                    double * b = colsum.data() + (size_t)(r + 1) * w;
                    FHF_VEC for(int c = 0; c < w; c++) b[c] = a[c] + s[c];
                }
                std::vector<double> & aw = accw[t];
                for(int r = 0; r < hh; r++)
                {
                    int a = std::max(0,r - tr), b = std::min(hh,r + tr + 1);
                    int r2 = std::clamp(r + dy,0,hh - 1);
                    for(int c = 0; c < w; c++)
                    {
                        int ca = std::max(0,c - tr), cb = std::min(w,c + tr + 1);
                        double area = (double)(b - a) * (cb - ca);
                        double dist = (colsum[(size_t)(b) * w + c] - colsum[(size_t)(a) * w + c]) / area;
                        if(dist >= 1e29) continue;
                        double wgt = std::exp(-std::max(0.0,dist - s2) * inv_h2);
                        if(wgt < 1e-12) continue;
                        size_t i = (size_t)(r) * w + c, j = (size_t)(r2) * w + std::clamp(c + dx,0,w - 1);
                        aw[i] += wgt;
                        for(size_t q = 0; q < nb; q++) accv[t][q][i] += wgt * bands[q]->v[j];
                    }
                }
            }
        });
    }
    for(auto & x : th) x.join();
    for(size_t b = 0; b < nb; b++)
    {
        Grid o(w,hh,NaNf);
        for(size_t i = 0; i < N; i++)
        {
            double sw = 0, sv = 0;
            for(unsigned t = 0; t < nt; t++) { sw += accw[t][i]; sv += accv[t][b][i]; }
            if(sw > 0 && !std::isnan(bands[b]->v[i])) o.v[i] = (float)(sv / sw);
        }
        out.push_back(std::move(o));
    }
    return out;
}

// --- morphology ------------------------------------------------------------------------------------------------------

// the maximum (or minimum) in a window of a row: van Herk / Gil-Werman, 3 comparisons per cell for any width
inline void RunMax(const float * in, float * out, int n, int hw, bool maximum)
{
    if(hw <= 0) { std::copy(in,in + n,out); return; }
    int k = 2 * hw + 1;
    float fill = maximum? -std::numeric_limits<float>::infinity() : std::numeric_limits<float>::infinity();
    int m = n + 2 * hw;
    int mb = ((m + k - 1) / k) * k;
    std::vector<float> x(mb,fill), g(mb), hb(mb);
    for(int i = 0; i < n; i++) x[i + hw] = std::isnan(in[i])? fill : in[i];
    auto op = [maximum](float a, float b){ return maximum? std::max(a,b) : std::min(a,b); };
    for(int s = 0; s < mb; s += k)
    {
        g[s] = x[s];
        for(int i = s + 1; i < s + k; i++) g[i] = op(g[i-1],x[i]);
        hb[s + k - 1] = x[s + k - 1];
        for(int i = s + k - 2; i >= s; i--) hb[i] = op(hb[i+1],x[i]);
    }
    for(int i = 0; i < n; i++) out[i] = op(hb[i],g[i + k - 1]);
}

// dilate (maximum) or erode (minimum) with a disk or a square of a radius in cells; missing cells stay missing
inline Grid Morph(const Grid & g, int radius, bool dilate, bool disk)
{
    Grid out(g.w,g.h,NaNf);
    std::vector<int> hw(2 * radius + 1);
    for(int dy = -radius; dy <= radius; dy++) hw[dy + radius] = disk? (int)(std::floor(std::sqrt(std::max(0.0,(radius + 0.5) * (radius + 0.5) - dy * dy)))) : radius;
    Rows(g.h,[&](int r)
    {
        std::vector<float> tmp(g.w), acc(g.w,dilate? -std::numeric_limits<float>::infinity() : std::numeric_limits<float>::infinity());
        for(int dy = -radius; dy <= radius; dy++)
        {
            int rr = r + dy;
            if(rr < 0 || rr >= g.h) continue;
            RunMax(g.Row(rr),tmp.data(),g.w,hw[dy + radius],dilate);
            float * a = acc.data();
            const float * t = tmp.data();
            if(dilate) { FHF_VEC for(int c = 0; c < g.w; c++) a[c] = a[c] > t[c]? a[c] : t[c]; }
            else { FHF_VEC for(int c = 0; c < g.w; c++) a[c] = a[c] < t[c]? a[c] : t[c]; }
        }
        float * o = out.Row(r);
        const float * in = g.Row(r);
        for(int c = 0; c < g.w; c++) o[c] = std::isnan(in[c]) || std::isinf(acc[c])? NaNf : acc[c];
    });
    return out;
}

inline Grid Morphology(const Grid & g, const std::string & op, int radius, bool disk, int iterations)
{
    auto rep = [&](const Grid & x, bool dil) { Grid y = x; for(int i = 0; i < std::max(1,iterations); i++) y = Morph(y,radius,dil,disk); return y; };
    if(op == "dilate") return rep(g,true);
    if(op == "erode") return rep(g,false);
    if(op == "open") return rep(rep(g,false),true);
    if(op == "close") return rep(rep(g,true),false);
    Grid out(g.w,g.h);
    if(op == "gradient") { Grid a = rep(g,true), b = rep(g,false); for(size_t i = 0; i < g.N(); i++) out.v[i] = a.v[i] - b.v[i]; return out; }
    if(op == "tophat") { Grid a = rep(rep(g,false),true); for(size_t i = 0; i < g.N(); i++) out.v[i] = g.v[i] - a.v[i]; return out; }
    if(op == "blackhat") { Grid a = rep(rep(g,true),false); for(size_t i = 0; i < g.N(); i++) out.v[i] = a.v[i] - g.v[i]; return out; }
    return Grid();
}

// --- edges -----------------------------------------------------------------------------------------------------------

// the gradient of a 3 x 3 operator (sobel, scharr, prewitt), per meter: gx to the east, gy to the north
inline void Gradient(const Grid & g, const std::string & op, double cx, double cy, Grid & gx, Grid & gy)
{
    double a = 1, b = 2, n = 8;
    if(op == "scharr") { a = 3; b = 10; n = 32; }
    else if(op == "prewitt") { a = 1; b = 1; n = 6; }
    gx = Grid(g.w,g.h,NaNf); gy = Grid(g.w,g.h,NaNf);
    Rows(g.h,[&](int r)
    {
        for(int c = 0; c < g.w; c++)
        {
            float z0 = g.At(r,c);
            if(std::isnan(z0)) continue;
            auto z = [&](int dr, int dc) { float v = g.Clamped(r + dr,c + dc); return std::isnan(v)? z0 : v; };
            double dx = (a * z(-1,1) + b * z(0,1) + a * z(1,1)) - (a * z(-1,-1) + b * z(0,-1) + a * z(1,-1));
            double dy = (a * z(-1,-1) + b * z(-1,0) + a * z(-1,1)) - (a * z(1,-1) + b * z(1,0) + a * z(1,1));
            gx.At(r,c) = (float)(dx / (n * cx));
            gy.At(r,c) = (float)(dy / (n * cy));
        }
    });
}

// the Laplacian (4 neighbours, per square meter)
inline Grid Laplacian(const Grid & g, double cx, double cy)
{
    Grid out(g.w,g.h,NaNf);
    Rows(g.h,[&](int r)
    {
        for(int c = 0; c < g.w; c++)
        {
            float z0 = g.At(r,c);
            if(std::isnan(z0)) continue;
            auto z = [&](int dr, int dc) { float v = g.Clamped(r + dr,c + dc); return std::isnan(v)? z0 : v; };
            out.At(r,c) = (float)((z(0,1) + z(0,-1) - 2 * z0) / (cx * cx) + (z(1,0) + z(-1,0) - 2 * z0) / (cy * cy));
        }
    });
    return out;
}

// the thresholds of Canny from a sensitivity (0 few edges, 1 many): the strongest gradients are edges for sure
inline void AutoThresholds(const Grid & mag, double sensitivity, double & low, double & high)
{
    std::vector<float> v;
    v.reserve(mag.N());
    for(float x : mag.v) if(!std::isnan(x) && x > 0) v.push_back(x);
    double s = std::clamp(sensitivity,0.0,1.0);
    if(high <= 0) high = Quantile(v,1.0 - (0.03 + 0.3 * s));
    if(low <= 0) low = 0.4 * high;
}

// Canny (1986): smoothing, gradient, thin edges at the maxima across the edge, and hysteresis: weak edges count when
// they touch a strong one. Returns 1 on an edge, 0 elsewhere; magnitude and direction (radians) of the gradient too
inline Grid Canny(const Grid & g, double sigma, double sensitivity, double low, double high, double cx, double cy, Grid * mag_out = nullptr, Grid * gx_out = nullptr, Grid * gy_out = nullptr)
{
    Grid s = sigma > 0? Gaussian(g,sigma,sigma) : g;
    Grid gx, gy;
    Gradient(s,"sobel",cx,cy,gx,gy);
    Grid mag(g.w,g.h,0.0f);
    for(size_t i = 0; i < g.N(); i++) mag.v[i] = std::isnan(gx.v[i])? 0.0f : std::hypot(gx.v[i],gy.v[i]);
    AutoThresholds(mag,sensitivity,low,high);
    //thin: only the maxima along the gradient (4 directions)
    Grid nms(g.w,g.h,0.0f);
    Rows(g.h,[&](int r)
    {
        if(r == 0 || r == g.h - 1) return;
        for(int c = 1; c < g.w - 1; c++)
        {
            float m = mag.At(r,c);
            if(m < low) continue;
            double ang = std::atan2(gy.At(r,c),gx.At(r,c)) * 180.0 / PI;
            if(ang < 0) ang += 180.0;
            float a, b;
            //(rows go south: a gradient to the north points to the row above)
            if(ang < 22.5 || ang >= 157.5) { a = mag.At(r,c-1); b = mag.At(r,c+1); }
            else if(ang < 67.5) { a = mag.At(r+1,c-1); b = mag.At(r-1,c+1); }
            else if(ang < 112.5) { a = mag.At(r-1,c); b = mag.At(r+1,c); }
            else { a = mag.At(r-1,c-1); b = mag.At(r+1,c+1); }
            if(m >= a && m > b) nms.At(r,c) = m;
        }
    });
    //hysteresis: grow the strong edges over the weak ones
    Grid out(g.w,g.h,0.0f);
    std::vector<int> stack;
    for(int r = 0; r < g.h; r++) for(int c = 0; c < g.w; c++) if(nms.At(r,c) >= high) { out.At(r,c) = 1; stack.push_back(r * g.w + c); }
    while(!stack.empty())
    {
        int i = stack.back(); stack.pop_back();
        int r = i / g.w, c = i % g.w;
        for(int dr = -1; dr <= 1; dr++) for(int dc = -1; dc <= 1; dc++)
        {
            int rr = r + dr, cc = c + dc;
            if(rr < 0 || cc < 0 || rr >= g.h || cc >= g.w || out.At(rr,cc) > 0) continue;
            if(nms.At(rr,cc) >= low) { out.At(rr,cc) = 1; stack.push_back(rr * g.w + cc); }
        }
    }
    KeepMissing(out,g);
    if(mag_out) *mag_out = mag;
    if(gx_out) *gx_out = gx;
    if(gy_out) *gy_out = gy;
    return out;
}

// --- detection as shapes ---------------------------------------------------------------------------------------------

using Pt = std::pair<double,double>;     // column, row (cell centres at .5)

// Douglas-Peucker on a chain of cells
inline void Simplify(const std::vector<Pt> & p, size_t a, size_t b, double tol, std::vector<char> & keep)
{
    if(b <= a + 1) return;
    double ax = p[a].first, ay = p[a].second, bx = p[b].first, by = p[b].second;
    double dx = bx - ax, dy = by - ay, l = std::hypot(dx,dy);
    double dmax = -1;
    size_t k = a;
    for(size_t i = a + 1; i < b; i++)
    {
        double d = l > 0? std::fabs(dy * (p[i].first - ax) - dx * (p[i].second - ay)) / l : std::hypot(p[i].first - ax,p[i].second - ay);
        if(d > dmax) { dmax = d; k = i; }
    }
    if(dmax > tol) { keep[k] = 1; Simplify(p,a,k,tol,keep); Simplify(p,k,b,tol,keep); }
}

// the chains of edge cells (8 neighbours) as lines of cells: from the ends first, then the closed ones
inline std::vector<std::vector<Pt>> TraceEdges(const Grid & edges, int min_cells, double tolerance)
{
    int w = edges.w, h = edges.h;
    std::vector<char> on(edges.N(),0), seen(edges.N(),0);
    for(size_t i = 0; i < edges.N(); i++) on[i] = edges.v[i] > 0.5f;
    auto nbrs = [&](int i, std::vector<int> & out)
    {
        out.clear();
        int r = i / w, c = i % w;
        for(int dr = -1; dr <= 1; dr++) for(int dc = -1; dc <= 1; dc++)
        {
            if(!dr && !dc) continue;
            int rr = r + dr, cc = c + dc;
            if(rr >= 0 && cc >= 0 && rr < h && cc < w && on[(size_t)(rr) * w + cc]) out.push_back(rr * w + cc);
        }
    };
    std::vector<std::vector<Pt>> lines;
    std::vector<int> nb;
    auto follow = [&](int start)
    {
        std::vector<Pt> chain;
        int cur = start;
        while(cur >= 0)
        {
            seen[(size_t)(cur)] = 1;
            chain.push_back({cur % w + 0.5,cur / w + 0.5});
            nbrs(cur,nb);
            int next = -1;
            //(the 4 neighbours before the diagonal ones: no corners cut)
            for(int pass = 0; pass < 2 && next < 0; pass++) for(int j : nb)
            {
                if(seen[(size_t)(j)]) continue;
                bool diag = (j / w != cur / w) && (j % w != cur % w);
                if((pass == 0) == !diag) { next = j; break; }
            }
            cur = next;
        }
        if((int)(chain.size()) < min_cells) return;
        std::vector<char> keep(chain.size(),0);
        keep.front() = keep.back() = 1;
        Simplify(chain,0,chain.size() - 1,tolerance,keep);
        std::vector<Pt> s;
        for(size_t i = 0; i < chain.size(); i++) if(keep[i]) s.push_back(chain[i]);
        lines.push_back(s);
    };
    for(int i = 0; i < w * h; i++)
    {
        if(!on[(size_t)(i)] || seen[(size_t)(i)]) continue;
        nbrs(i,nb);
        if(nb.size() == 1) follow(i);
    }
    for(int i = 0; i < w * h; i++) if(on[(size_t)(i)] && !seen[(size_t)(i)]) follow(i);
    return lines;
}

// straight lines (a Hough transform as HoughLinesP of OpenCV): the strongest line of the edge cells first, its
// segments with gaps of at most max_gap cells and at least min_length cells; their cells vote no more, then the next
struct Segment { Pt a, b; int votes; };
inline std::vector<Segment> HoughLines(const Grid & edges, int min_votes, double min_length, double max_gap, int max_lines)
{
    int w = edges.w, h = edges.h;
    const int nth = 180;
    double diag = std::hypot(w,h);
    int nrho = (int)(2 * diag) + 2;
    std::vector<double> cs(nth), sn(nth);
    for(int t = 0; t < nth; t++) { cs[t] = std::cos(t * PI / nth); sn[t] = std::sin(t * PI / nth); }
    std::vector<Pt> pts;
    for(int r = 0; r < h; r++) for(int c = 0; c < w; c++) if(edges.At(r,c) > 0.5f) pts.push_back({c + 0.5,r + 0.5});
    std::vector<int> acc((size_t)(nth) * nrho,0);
    std::vector<char> used(pts.size(),0);
    auto vote = [&](size_t i, int d)
    {
        for(int t = 0; t < nth; t++)
        {
            int rho = (int)(std::lround(pts[i].first * cs[t] + pts[i].second * sn[t] + diag));
            acc[(size_t)(t) * nrho + rho] += d;
        }
    };
    for(size_t i = 0; i < pts.size(); i++) vote(i,1);
    std::vector<Segment> out;
    std::vector<char> dead((size_t)(nth) * nrho,0);
    while((int)(out.size()) < max_lines)
    {
        size_t best = 0;
        int bv = -1;
        for(size_t k = 0; k < acc.size(); k++) if(!dead[k] && acc[k] > bv) { bv = acc[k]; best = k; }
        if(bv < min_votes) break;
        dead[best] = 1;
        int t = (int)(best / nrho);
        double rho = (double)(best % nrho) - diag;
        //the cells near the line, ordered along it
        double ux = -sn[t], uy = cs[t];
        std::vector<std::pair<double,size_t>> on;
        for(size_t i = 0; i < pts.size(); i++)
        {
            if(used[i]) continue;
            double d = pts[i].first * cs[t] + pts[i].second * sn[t] - rho;
            if(std::fabs(d) <= 1.0) on.push_back({pts[i].first * ux + pts[i].second * uy,i});
        }
        std::sort(on.begin(),on.end());
        size_t s = 0;
        for(size_t k = 1; k <= on.size(); k++)
        {
            if(k < on.size() && on[k].first - on[k-1].first <= max_gap + 1.0) continue;
            //(the run from s to k-1)
            if(k > s && on[k-1].first - on[s].first + 1.0 >= min_length)
            {
                double a = on[s].first, b = on[k-1].first;
                Segment sg;
                sg.a = {rho * cs[t] + a * ux,rho * sn[t] + a * uy};
                sg.b = {rho * cs[t] + b * ux,rho * sn[t] + b * uy};
                sg.votes = (int)(k - s);
                out.push_back(sg);
                for(size_t q = s; q < k; q++) { used[on[q].second] = 1; vote(on[q].second,-1); }
            }
            s = k;
        }
    }
    return out;
}

// circles (the Hough gradient method of OpenCV HoughCircles): every edge cell votes for centres along its gradient,
// the strongest centres get the radius most edge cells lie at; support: the part of the circle with edge cells
struct Circle { double x, y, r, support; };
inline std::vector<Circle> HoughCircles(const Grid & edges, const Grid & gx, const Grid & gy, double rmin, double rmax, double min_dist, double min_support, int max_circles)
{
    int w = edges.w, h = edges.h;
    Grid acc(w,h,0.0f);
    std::vector<std::pair<int,int>> pts;
    for(int r = 0; r < h; r++) for(int c = 0; c < w; c++)
    {
        if(edges.At(r,c) < 0.5f) continue;
        pts.push_back({r,c});
        double ax = gx.At(r,c), ay = -gy.At(r,c), l = std::hypot(ax,ay);
        if(!(l > 0)) continue;
        ax /= l; ay /= l;
        for(int sgn = -1; sgn <= 1; sgn += 2) for(double rad = rmin; rad <= rmax; rad += 1.0)
        {
            int cc = (int)(std::lround(c + sgn * ax * rad)), rr = (int)(std::lround(r + sgn * ay * rad));
            if(rr >= 0 && cc >= 0 && rr < h && cc < w) acc.At(rr,cc) += 1.0f;
        }
    }
    acc = BoxMean(acc,1,1);
    //the local maxima, strongest first
    std::vector<std::pair<float,int>> cand;
    float amax = 0;
    for(float x : acc.v) amax = std::max(amax,x);
    for(int r = 1; r < h - 1; r++) for(int c = 1; c < w - 1; c++)
    {
        float v = acc.At(r,c);
        if(v < 0.1f * amax || v <= 0) continue;
        bool peak = true;
        for(int dr = -1; dr <= 1 && peak; dr++) for(int dc = -1; dc <= 1; dc++) if((dr || dc) && acc.At(r+dr,c+dc) > v) { peak = false; break; }
        if(peak) cand.push_back({v,r * w + c});
    }
    std::sort(cand.begin(),cand.end(),[](const auto & a, const auto & b){ return a.first > b.first; });
    std::vector<Circle> out;
    for(auto & cd : cand)
    {
        if((int)(out.size()) >= max_circles) break;
        double cy0 = cd.second / w + 0.5, cx0 = cd.second % w + 0.5;
        //(not the centre of another circle, nor inside one found already)
        bool taken = false;
        for(const Circle & o : out) if(std::hypot(o.x - cx0,o.y - cy0) < std::max(min_dist,o.r)) { taken = true; break; }
        if(taken) continue;
        //the edge cells around the centre whose gradient points to (or away from) it: on the circle, not on a line
        //that passes by
        struct Rad { double d, a; };
        std::vector<Rad> rad;
        for(auto & p : pts)
        {
            double dx = p.second + 0.5 - cx0, dy = p.first + 0.5 - cy0, d = std::hypot(dx,dy);
            if(d < rmin - 1.5 || d > rmax + 1.5 || d <= 0) continue;
            double ax = gx.At(p.first,p.second), ay = gy.At(p.first,p.second), l = std::hypot(ax,ay);
            if(!(l > 0)) continue;
            //(gx: to the east, gy: to the north; the rows go south)
            double cosang = (ax * dx - ay * dy) / (l * d);
            if(std::fabs(cosang) < 0.85) continue;
            rad.push_back({d,std::atan2(dy,dx)});
        }
        //the radius with the most of these cells for its circumference
        int nb = (int)(rmax) + 3;
        std::vector<int> hist(nb,0);
        for(const Rad & q : rad) hist[std::min(nb - 1,(int)(std::lround(q.d)))]++;
        int br = -1;
        double bs = 0;
        for(int k = std::max(1,(int)(std::ceil(rmin))); k < nb - 1 && k <= rmax; k++)
        {
            double cnt = hist[k] + hist[k-1] + hist[k+1];
            double sc = cnt / (2.0 * PI * k);
            if(sc > bs) { bs = sc; br = k; }
        }
        if(br < 0) continue;
        //the support: the part of the circumference (in 36 sectors) with such cells at that radius
        std::vector<char> sector(36,0);
        double sd = 0, n = 0;
        for(const Rad & q : rad)
        {
            if(std::fabs(q.d - br) > 1.5) continue;
            sector[std::clamp((int)((q.a + PI) / (2.0 * PI) * 36.0),0,35)] = 1;
            sd += q.d; n++;
        }
        double support = 0;
        for(char x : sector) support += x;
        support /= 36.0;
        if(support < min_support) continue;
        out.push_back({cx0,cy0,n > 0? sd / n : (double)(br),support});
    }
    return out;
}

// objects (connected cells of the foreground, 8 neighbours) as rotated rectangles (minAreaRect of OpenCV, from the
// convex hull with rotating calipers); fill: the part of the rectangle the object covers
struct Box { Pt c; double len, wid, angle, fill; int cells; std::vector<Pt> corners; };
inline double Cross(const Pt & o, const Pt & a, const Pt & b) { return (a.first - o.first) * (b.second - o.second) - (a.second - o.second) * (b.first - o.first); }
inline std::vector<Pt> ConvexHull(std::vector<Pt> p)
{
    std::sort(p.begin(),p.end());
    p.erase(std::unique(p.begin(),p.end()),p.end());
    if(p.size() < 3) return p;
    std::vector<Pt> hull(2 * p.size());
    size_t k = 0;
    for(size_t i = 0; i < p.size(); i++) { while(k >= 2 && Cross(hull[k-2],hull[k-1],p[i]) <= 0) k--; hull[k++] = p[i]; }
    for(size_t i = p.size() - 1, t = k + 1; i > 0; i--) { while(k >= t && Cross(hull[k-2],hull[k-1],p[i-1]) <= 0) k--; hull[k++] = p[i-1]; }
    hull.resize(k - 1);
    return hull;
}
inline std::vector<Box> DetectBoxes(const Grid & fg, int min_cells, int max_cells, double min_fill, double max_aspect)
{
    int w = fg.w, h = fg.h;
    std::vector<int> label(fg.N(),-1);
    std::vector<Box> out;
    std::vector<int> stack;
    for(int i = 0; i < w * h; i++)
    {
        if(label[(size_t)(i)] >= 0 || !(fg.v[(size_t)(i)] > 0.5f)) continue;
        std::vector<Pt> corners;
        int cells = 0;
        stack.push_back(i);
        label[(size_t)(i)] = i;
        while(!stack.empty())
        {
            int j = stack.back(); stack.pop_back();
            int r = j / w, c = j % w;
            cells++;
            corners.push_back({(double)(c),(double)(r)}); corners.push_back({c + 1.0,(double)(r)});
            corners.push_back({(double)(c),r + 1.0}); corners.push_back({c + 1.0,r + 1.0});
            for(int dr = -1; dr <= 1; dr++) for(int dc = -1; dc <= 1; dc++)
            {
                int rr = r + dr, cc = c + dc;
                if(rr < 0 || cc < 0 || rr >= h || cc >= w) continue;
                size_t k = (size_t)(rr) * w + cc;
                if(label[k] < 0 && fg.v[k] > 0.5f) { label[k] = i; stack.push_back(rr * w + cc); }
            }
        }
        if(cells < min_cells || (max_cells > 0 && cells > max_cells)) continue;
        std::vector<Pt> hull = ConvexHull(corners);
        if(hull.size() < 3) continue;
        //rotating calipers: the smallest rectangle has a side along an edge of the hull
        double best = 1e300;
        Box bx{};
        for(size_t e = 0; e < hull.size(); e++)
        {
            const Pt & a = hull[e], & b = hull[(e + 1) % hull.size()];
            double ux = b.first - a.first, uy = b.second - a.second, l = std::hypot(ux,uy);
            if(l <= 0) continue;
            ux /= l; uy /= l;
            double s0 = 1e300, s1 = -1e300, t0 = 1e300, t1 = -1e300;
            for(const Pt & q : hull)
            {
                double s = q.first * ux + q.second * uy, t = -q.first * uy + q.second * ux;
                s0 = std::min(s0,s); s1 = std::max(s1,s); t0 = std::min(t0,t); t1 = std::max(t1,t);
            }
            double area = (s1 - s0) * (t1 - t0);
            if(area < best)
            {
                best = area;
                double L = s1 - s0, W = t1 - t0;
                bx.corners = {{s0 * ux - t0 * uy,s0 * uy + t0 * ux},{s1 * ux - t0 * uy,s1 * uy + t0 * ux},{s1 * ux - t1 * uy,s1 * uy + t1 * ux},{s0 * ux - t1 * uy,s0 * uy + t1 * ux}};
                bx.c = {0.5 * (s0 + s1) * ux - 0.5 * (t0 + t1) * uy,0.5 * (s0 + s1) * uy + 0.5 * (t0 + t1) * ux};
                bx.len = std::max(L,W); bx.wid = std::min(L,W);
                double ang = std::atan2(-(L >= W? uy : ux),(L >= W? ux : -uy)) * 180.0 / PI;   //(map angle: rows go south)
                while(ang < 0) ang += 180.0;
                while(ang >= 180.0) ang -= 180.0;
                bx.angle = ang;
            }
        }
        if(!(best > 0)) continue;
        bx.cells = cells;
        bx.fill = cells / best;
        if(bx.fill < min_fill || bx.len / std::max(1e-9,bx.wid) > max_aspect) continue;
        out.push_back(bx);
    }
    return out;
}

// Otsu's threshold of the values (the split with the largest variance between the two classes)
inline double Otsu(const Grid & g)
{
    float lo = std::numeric_limits<float>::infinity(), hi = -lo;
    for(float x : g.v) if(!std::isnan(x)) { lo = std::min(lo,x); hi = std::max(hi,x); }
    if(!(hi > lo)) return lo;
    const int nb = 256;
    std::vector<double> hist(nb,0.0);
    double n = 0;
    for(float x : g.v) if(!std::isnan(x)) { hist[std::min(nb - 1,(int)((x - lo) / (hi - lo) * nb))] += 1; n++; }
    double sum = 0;
    for(int i = 0; i < nb; i++) sum += i * hist[i];
    double wb = 0, sb = 0, best = -1, t = 0;
    for(int i = 0; i < nb; i++)
    {
        wb += hist[i];
        if(wb == 0 || wb == n) continue;
        sb += i * hist[i];
        double mb = sb / wb, mf = (sum - sb) / (n - wb);
        double between = wb * (n - wb) * (mb - mf) * (mb - mf);
        if(between > best) { best = between; t = i + 1; }
    }
    return lo + t / nb * (hi - lo);
}

// --- filling gaps ----------------------------------------------------------------------------------------------------

// the 8 directions of the sweeps (rows, columns)
const int DIRS[8][2] = {{0,1},{0,-1},{1,0},{-1,0},{1,1},{1,-1},{-1,1},{-1,-1}};

// sweeps in 8 directions: for every missing cell the nearest value in each direction and how far it is (cells); a
// cell depends only on the cell before it in the direction, so a sweep over the rows runs over all columns at once
// (vectorized), and a sweep along the rows runs every row on its own core
inline void Sweeps(const Grid & g, std::vector<Grid> & val, std::vector<Grid> & dist)
{
    int w = g.w, h = g.h;
    val.assign(8,Grid()); dist.assign(8,Grid());
    for(int d = 0; d < 8; d++)
    {
        int dr = DIRS[d][0], dc = DIRS[d][1];
        double step = (dr != 0 && dc != 0)? std::sqrt(2.0) : 1.0;
        Grid & V = val[d];
        Grid & D = dist[d];
        V = g;
        D = Grid(w,h,0.0f);
        for(size_t i = 0; i < g.N(); i++) if(std::isnan(g.v[i])) D.v[i] = std::numeric_limits<float>::infinity();
        if(dr == 0)
        {
            Rows(h,[&](int r)
            {
                float * v = V.Row(r), * di = D.Row(r);
                if(dc > 0) { for(int c = 1; c < w; c++) if(std::isnan(v[c]) && !std::isnan(v[c-1])) { v[c] = v[c-1]; di[c] = di[c-1] + (float)(step); } }
                else { for(int c = w - 2; c >= 0; c--) if(std::isnan(v[c]) && !std::isnan(v[c+1])) { v[c] = v[c+1]; di[c] = di[c+1] + (float)(step); } }
            });
        }else
        {
            int r0 = dr > 0? 1 : h - 2, r1 = dr > 0? h : -1;
            for(int r = r0; r != r1; r += dr)
            {
                float * v = V.Row(r), * di = D.Row(r);
                const float * pv = V.Row(r - dr), * pd = D.Row(r - dr);
                int c0 = std::max(0,dc), c1 = std::min(w,w + dc);
                for(int c = c0; c < c1; c++)
                {
                    bool take = std::isnan(v[c]) && !std::isnan(pv[c - dc]);
                    v[c] = take? pv[c - dc] : v[c];
                    di[c] = take? pd[c - dc] + (float)(step) : di[c];
                }
            }
        }
    }
}

// relaxation of the gap cells towards a harmonic (order 1, Laplace: a membrane) or biharmonic surface (order 2, thin
// plate: the slopes continue into the gap); red and black cells in turn, every row on its own core
inline void Relax(Grid & u, const std::vector<char> & gap, int order, int iterations, double omega = 1.7)
{
    int w = u.w, h = u.h;
    for(int it = 0; it < iterations && ((it & 15) != 0 || fhgis::Tick((double)(it) / iterations)); it++)
    {
        for(int colour = 0; colour < 2; colour++)
        {
            Rows(h,[&](int r)
            {
                for(int c = (r + colour) % 2; c < w; c += 2)
                {
                    size_t i = (size_t)(r) * w + c;
                    if(!gap[i]) continue;
                    auto z = [&](int dr, int dc) {
                        //(outside: mirrored)
                        int rr = r + dr, cc = c + dc;
                        if(rr < 0) rr = -rr; if(rr >= h) rr = 2 * h - 2 - rr;
                        if(cc < 0) cc = -cc; if(cc >= w) cc = 2 * w - 2 - cc;
                        rr = std::clamp(rr,0,h - 1); cc = std::clamp(cc,0,w - 1);
                        return (double)(u.v[(size_t)(rr) * w + cc]);
                    };
                    double nv = NAN;
                    if(order > 1) nv = (8.0 * (z(-1,0) + z(1,0) + z(0,-1) + z(0,1)) - 2.0 * (z(-1,-1) + z(-1,1) + z(1,-1) + z(1,1)) - (z(-2,0) + z(2,0) + z(0,-2) + z(0,2))) / 20.0;
                    if(std::isnan(nv))
                    {
                        //(harmonic, or next to cells that stay missing: the mean of the neighbours with a value)
                        double s = 0;
                        int n = 0;
                        for(double x : {z(-1,0),z(1,0),z(0,-1),z(0,1)}) if(!std::isnan(x)) { s += x; n++; }
                        if(n == 0) continue;
                        nv = s / n;
                    }
                    double old = u.v[i];
                    u.v[i] = (float)(old + omega * (nv - old));
                }
            });
        }
    }
}

// the gaps of a grid filled from the sweeps: inverse distance weights (power 2) of the 8 nearest values;
// low_bias 0..1 prefers the lower values (as the fill of FastFlood: under removed buildings and trees the terrain is
// the lower side); max_dist: farther stays missing
inline Grid SweepFill(const Grid & g, double max_dist, double low_bias)
{
    std::vector<Grid> val, dist;
    Sweeps(g,val,dist);
    Grid out = g;
    Rows(g.h,[&](int r)
    {
        for(int c = 0; c < g.w; c++)
        {
            size_t i = (size_t)(r) * g.w + c;
            if(!std::isnan(g.v[i])) continue;
            double lo = 1e300, hi = -1e300;
            for(int d = 0; d < 8; d++) { float v = val[d].v[i]; if(!std::isnan(v) && dist[d].v[i] <= max_dist) { lo = std::min(lo,(double)(v)); hi = std::max(hi,(double)(v)); } }
            if(lo > hi) continue;
            double range = std::max(1e-6,hi - lo), sw = 0, sv = 0;
            for(int d = 0; d < 8; d++)
            {
                float v = val[d].v[i], dd = dist[d].v[i];
                if(std::isnan(v) || dd > max_dist) continue;
                double scale = 1.0 - low_bias + low_bias * (0.05 + 0.95 * (v - lo) / range);
                double wgt = 1.0 / std::max(1e-6,scale * scale * dd * dd);
                sw += wgt; sv += wgt * v;
            }
            out.v[i] = (float)(sv / sw);
        }
    });
    return out;
}

// harmonic or biharmonic filling, coarse to fine: the gaps of a grid of half the size are filled first and give the
// start values of the finer one (a few iterations per level are then enough, also for large gaps)
inline void FillLevels(Grid & u, const std::vector<char> & gap, int order, int iterations)
{
    int w = u.w, h = u.h;
    if(std::min(w,h) > 24)
    {
        int cw = (w + 1) / 2, ch = (h + 1) / 2;
        Grid cu(cw,ch,NaNf);
        std::vector<char> cg((size_t)(cw) * ch,0);
        for(int r = 0; r < ch; r++) for(int c = 0; c < cw; c++)
        {
            double s = 0; int n = 0;
            for(int a = 0; a < 2; a++) for(int b = 0; b < 2; b++)
            {
                int rr = 2 * r + a, cc = 2 * c + b;
                if(rr >= h || cc >= w) continue;
                size_t i = (size_t)(rr) * w + cc;
                if(!gap[i]) { s += u.v[i]; n++; }
            }
            if(n > 0) cu.At(r,c) = (float)(s / n); else { cg[(size_t)(r) * cw + c] = 1; cu.At(r,c) = 0; }
        }
        //(the start values of the coarse gaps: from the sweeps)
        Grid tmp = cu;
        for(size_t i = 0; i < tmp.N(); i++) if(cg[i]) tmp.v[i] = NaNf;
        Grid st = SweepFill(tmp,1e30,0.0);
        for(size_t i = 0; i < cu.N(); i++) if(cg[i]) cu.v[i] = std::isnan(st.v[i])? 0.0f : st.v[i];
        FillLevels(cu,cg,order,iterations);
        //bilinear from the coarse grid into the gaps
        for(int r = 0; r < h; r++) for(int c = 0; c < w; c++)
        {
            size_t i = (size_t)(r) * w + c;
            if(!gap[i]) continue;
            double y = (r - 0.5) / 2.0, x = (c - 0.5) / 2.0;
            int y0 = (int)(std::floor(y)), x0 = (int)(std::floor(x));
            double ty = y - y0, tx = x - x0;
            auto q = [&](int rr, int cc) { return (double)(cu.Clamped(rr,cc)); };
            u.v[i] = (float)((1 - ty) * ((1 - tx) * q(y0,x0) + tx * q(y0,x0 + 1)) + ty * ((1 - tx) * q(y0 + 1,x0) + tx * q(y0 + 1,x0 + 1)));
        }
    }
    Relax(u,gap,1,iterations);
    if(order >= 2) Relax(u,gap,2,iterations,1.0);
}

// fast marching inpainting (Telea 2004, cv::INPAINT_TELEA): the gap is filled from its edge inward in the order of
// the distance to the edge; every cell from the known cells within a radius, each extended with its gradient and
// weighted by direction, distance and level
inline Grid Telea(const Grid & g, double radius)
{
    int w = g.w, h = g.h;
    const float INF = std::numeric_limits<float>::infinity();
    std::vector<float> T(g.N(),INF);
    std::vector<char> state(g.N(),0);           //0 known, 1 band, 2 inside
    Grid I = g;
    using Item = std::pair<float,int>;
    std::priority_queue<Item,std::vector<Item>,std::greater<Item>> heap;
    for(size_t i = 0; i < g.N(); i++)
    {
        if(!std::isnan(g.v[i])) { T[i] = 0; state[i] = 0; } else state[i] = 2;
    }
    auto solve = [&](int r1, int c1, int r2, int c2) -> float
    {
        //(the eikonal equation from two neighbours)
        float sol = INF;
        if(r1 < 0 || r1 >= h || c1 < 0 || c1 >= w || r2 < 0 || r2 >= h || c2 < 0 || c2 >= w) return sol;
        size_t a = (size_t)(r1) * w + c1, b = (size_t)(r2) * w + c2;
        if(state[a] == 0 && state[b] == 0)
        {
            float d = 2.0f - (T[a] - T[b]) * (T[a] - T[b]);
            if(d > 0)
            {
                float rr = std::sqrt(d), s = (T[a] - rr + T[b]) / 2.0f;
                if(s >= T[a] && s >= T[b]) sol = s;
                else { s += rr; if(s >= T[a] && s >= T[b]) sol = s; }
            }
        }else if(state[a] == 0) sol = 1.0f + T[a];
        else if(state[b] == 0) sol = 1.0f + T[b];
        return sol;
    };
    //the band: missing cells next to known ones
    for(int r = 0; r < h; r++) for(int c = 0; c < w; c++)
    {
        size_t i = (size_t)(r) * w + c;
        if(state[i] != 2) continue;
        bool edge = false;
        const int nb4[4][2] = {{-1,0},{1,0},{0,-1},{0,1}};
        for(auto & d : nb4) { int rr = r + d[0], cc = c + d[1]; if(rr >= 0 && cc >= 0 && rr < h && cc < w && state[(size_t)(rr) * w + cc] == 0) edge = true; }
        if(edge) { state[i] = 1; T[i] = 1.0f; heap.push({1.0f,(int)(i)}); }
    }
    int rad = std::max(1,(int)(std::ceil(radius)));
    auto inpaint = [&](int r, int c)
    {
        size_t i = (size_t)(r) * w + c;
        //the direction of the distance (gradient of T)
        auto Tat = [&](int rr, int cc) -> float { if(rr < 0 || cc < 0 || rr >= h || cc >= w) return INF; return T[(size_t)(rr) * w + cc]; };
        double gtx = 0, gty = 0;
        { float a = Tat(r,c+1), b = Tat(r,c-1); if(a < INF && b < INF) gtx = (a - b) / 2; else if(a < INF) gtx = a - T[i]; else if(b < INF) gtx = T[i] - b; }
        { float a = Tat(r+1,c), b = Tat(r-1,c); if(a < INF && b < INF) gty = (a - b) / 2; else if(a < INF) gty = a - T[i]; else if(b < INF) gty = T[i] - b; }
        double Ia = 0, s = 0;
        for(int rr = std::max(0,r - rad); rr <= std::min(h - 1,r + rad); rr++) for(int cc = std::max(0,c - rad); cc <= std::min(w - 1,c + rad); cc++)
        {
            size_t j = (size_t)(rr) * w + cc;
            if(state[j] != 0 || std::isnan(I.v[j])) continue;
            double vy = r - rr, vx = c - cc, len2 = vx * vx + vy * vy;
            if(len2 > radius * radius || len2 == 0) continue;
            double len = std::sqrt(len2);
            double dir = std::fabs(vx * gtx + vy * gty) / len;
            if(dir < 1e-6) dir = 1e-6;
            double dst = 1.0 / len2;
            double lev = 1.0 / (1.0 + std::fabs(T[j] - T[i]));
            double wgt = dir * dst * lev;
            //(the gradient of the image at the known cell, from known neighbours)
            auto known = [&](int a, int b) { return a >= 0 && b >= 0 && a < h && b < w && state[(size_t)(a) * w + b] == 0 && !std::isnan(I.v[(size_t)(a) * w + b]); };
            double gx = 0, gy = 0;
            if(known(rr,cc+1) && known(rr,cc-1)) gx = (I.At(rr,cc+1) - I.At(rr,cc-1)) / 2;
            else if(known(rr,cc+1)) gx = I.At(rr,cc+1) - I.At(rr,cc);
            else if(known(rr,cc-1)) gx = I.At(rr,cc) - I.At(rr,cc-1);
            if(known(rr+1,cc) && known(rr-1,cc)) gy = (I.At(rr+1,cc) - I.At(rr-1,cc)) / 2;
            else if(known(rr+1,cc)) gy = I.At(rr+1,cc) - I.At(rr,cc);
            else if(known(rr-1,cc)) gy = I.At(rr,cc) - I.At(rr-1,cc);
            Ia += wgt * (I.v[j] + gx * vx + gy * vy);
            s += wgt;
        }
        if(s > 0) I.v[i] = (float)(Ia / s);
    };
    while(!heap.empty())
    {
        Item it = heap.top(); heap.pop();
        size_t i = (size_t)(it.second);
        if(state[i] == 0) continue;
        int r = it.second / w, c = it.second % w;
        state[i] = 0;
        inpaint(r,c);
        const int nb4[4][2] = {{-1,0},{1,0},{0,-1},{0,1}};
        for(auto & d : nb4)
        {
            int rr = r + d[0], cc = c + d[1];
            if(rr < 0 || cc < 0 || rr >= h || cc >= w) continue;
            size_t j = (size_t)(rr) * w + cc;
            if(state[j] == 0) continue;
            float t = std::min({solve(rr - 1,cc,rr,cc - 1),solve(rr + 1,cc,rr,cc - 1),solve(rr - 1,cc,rr,cc + 1),solve(rr + 1,cc,rr,cc + 1)});
            if(t < T[j]) { T[j] = t; state[j] = 1; heap.push({t,(int)(j)}); }
        }
    }
    return I;
}

// --- shape from shading ----------------------------------------------------------------------------------------------

// the brightness of a slope p = dz/dx (east), q = dz/dy (north) for a light from an azimuth and altitude (Lambert, as a
// hillshade: 1 facing the light), and its derivatives
inline double Reflectance(double p, double q, double a, double b, double c, double & Rp, double & Rq)
{
    double B = std::sqrt(1.0 + p * p + q * q);
    double A = -p * a - q * b + c;
    Rp = (-a - A * p / (B * B)) / B;
    Rq = (-b - A * q / (B * B)) / B;
    return A / B;
}

// the elevation from the gradients p, q (a Poisson equation, red-black relaxation)
inline void Integrate(const Grid & p, const Grid & q, double cx, double cy, Grid & z, int iterations)
{
    int w = z.w, h = z.h;
    Grid div(w,h,0.0f);
    for(int r = 0; r < h; r++) for(int c = 0; c < w; c++)
    {
        //(rows go south: d/dy = -d/drow)
        double dp = (p.Clamped(r,c+1) - p.Clamped(r,c-1)) / (2 * cx);
        double dq = -(q.Clamped(r+1,c) - q.Clamped(r-1,c)) / (2 * cy);
        div.At(r,c) = (float)(dp + dq);
    }
    double ax = 1.0 / (cx * cx), ay = 1.0 / (cy * cy), den = 2 * (ax + ay);
    for(int it = 0; it < iterations; it++) for(int colour = 0; colour < 2; colour++)
    {
        Rows(h,[&](int r)
        {
            for(int c = (r + colour) % 2; c < w; c += 2)
            {
                double s = ax * (z.Clamped(r,c-1) + z.Clamped(r,c+1)) + ay * (z.Clamped(r-1,c) + z.Clamped(r+1,c)) - div.At(r,c);
                double nv = s / den, old = z.At(r,c);
                z.At(r,c) = (float)(old + 1.8 * (nv - old));
            }
        });
    }
}

// shape from shading: the elevation that gives an image of the brightness (a hillshade, 0 to 1) with a light from
// an azimuth and altitude (Horn 1989: the slopes towards the brightness with smoothness, made integrable by an
// elevation every few iterations; coarse to fine). The level of the result is free (mean 0)
inline Grid ShapeFromShading(const Grid & img, double az_deg, double alt_deg, double cx, double cy, int iterations, double smooth)
{
    int w = img.w, h = img.h;
    double az = az_deg * PI / 180.0, alt = alt_deg * PI / 180.0;
    double a = std::sin(az) * std::cos(alt), b = std::cos(az) * std::cos(alt), c0 = std::sin(alt);
    Grid z(w,h,0.0f);
    if(std::min(w,h) > 32)
    {
        int cw = (w + 1) / 2, ch = (h + 1) / 2;
        Grid ci(cw,ch,0.0f);
        for(int r = 0; r < ch; r++) for(int c = 0; c < cw; c++)
        {
            double s = 0; int n = 0;
            for(int u = 0; u < 2; u++) for(int v = 0; v < 2; v++) { int rr = 2 * r + u, cc = 2 * c + v; if(rr < h && cc < w && !std::isnan(img.At(rr,cc))) { s += img.At(rr,cc); n++; } }
            ci.At(r,c) = n > 0? (float)(s / n) : NaNf;
        }
        Grid zc = ShapeFromShading(ci,az_deg,alt_deg,2 * cx,2 * cy,iterations,smooth);
        for(int r = 0; r < h; r++) for(int c = 0; c < w; c++)
        {
            double y = (r - 0.5) / 2.0, x = (c - 0.5) / 2.0;
            int y0 = (int)(std::floor(y)), x0 = (int)(std::floor(x));
            double ty = y - y0, tx = x - x0;
            auto q = [&](int rr, int cc) { return (double)(zc.Clamped(rr,cc)); };
            z.At(r,c) = (float)((1 - ty) * ((1 - tx) * q(y0,x0) + tx * q(y0,x0 + 1)) + ty * ((1 - tx) * q(y0 + 1,x0) + tx * q(y0 + 1,x0 + 1)));
        }
    }
    Grid p(w,h,0.0f), q(w,h,0.0f), np(w,h), nq(w,h);
    auto fromZ = [&]()
    {
        for(int r = 0; r < h; r++) for(int c = 0; c < w; c++)
        {
            p.At(r,c) = (float)((z.Clamped(r,c+1) - z.Clamped(r,c-1)) / (2 * cx));
            q.At(r,c) = (float)(-(z.Clamped(r+1,c) - z.Clamped(r-1,c)) / (2 * cy));
        }
    };
    fromZ();
    int every = 10;
    for(int it = 0; it < iterations && ((it & 15) != 0 || fhgis::Tick((double)(it) / iterations)); it++)
    {
        Rows(h,[&](int r)
        {
            for(int c = 0; c < w; c++)
            {
                double pb = 0.25 * (p.Clamped(r,c-1) + p.Clamped(r,c+1) + p.Clamped(r-1,c) + p.Clamped(r+1,c));
                double qb = 0.25 * (q.Clamped(r,c-1) + q.Clamped(r,c+1) + q.Clamped(r-1,c) + q.Clamped(r+1,c));
                double E = img.At(r,c);
                if(std::isnan(E)) { np.At(r,c) = (float)(pb); nq.At(r,c) = (float)(qb); continue; }
                double Rp, Rq, R = Reflectance(pb,qb,a,b,c0,Rp,Rq);
                double e = E - R;
                np.At(r,c) = (float)(std::clamp(pb + e * Rp / smooth,-10.0,10.0));
                nq.At(r,c) = (float)(std::clamp(qb + e * Rq / smooth,-10.0,10.0));
            }
        });
        std::swap(p,np); std::swap(q,nq);
        if((it + 1) % every == 0 || it == iterations - 1)
        {
            Integrate(p,q,cx,cy,z,20);
            fromZ();
        }
    }
    double m = 0;
    for(float x : z.v) m += x;
    m /= std::max<size_t>(1,z.N());
    for(float & x : z.v) x -= (float)(m);
    return z;
}

// --- noise -----------------------------------------------------------------------------------------------------------

// noise for tests of filters: gaussian (standard deviation amount), uniform (-amount to amount), salt and pepper (a
// part amount of the cells set to the lowest or highest value)
inline Grid AddNoise(const Grid & g, const std::string & kind, double amount, unsigned seed)
{
    Grid out = g;
    std::mt19937 rng(seed);
    std::normal_distribution<double> nd(0.0,1.0);
    std::uniform_real_distribution<double> ud(0.0,1.0);
    float lo = std::numeric_limits<float>::infinity(), hi = -lo;
    for(float x : g.v) if(!std::isnan(x)) { lo = std::min(lo,x); hi = std::max(hi,x); }
    for(float & x : out.v)
    {
        if(std::isnan(x)) continue;
        if(kind == "salt_pepper") { double u = ud(rng); if(u < amount / 2) x = lo; else if(u < amount) x = hi; }
        else if(kind == "uniform") x += (float)(amount * (2 * ud(rng) - 1));
        else x += (float)(amount * nd(rng));
    }
    return out;
}

// --- segmentation ----------------------------------------------------------------------------------------------------

// the bands scaled to a standard deviation of 1 (distances over bands of other units count alike)
inline std::vector<Grid> Standardized(const std::vector<const Grid *> & bands)
{
    std::vector<Grid> out;
    for(const Grid * b : bands)
    {
        double s = 0, s2 = 0, n = 0;
        for(float x : b->v) if(!std::isnan(x)) { s += x; s2 += (double)(x) * x; n++; }
        double m = n > 0? s / n : 0, sd = n > 1? std::sqrt(std::max(1e-30,s2 / n - m * m)) : 1;
        Grid g = *b;
        for(float & x : g.v) if(!std::isnan(x)) x = (float)((x - m) / sd);
        out.push_back(std::move(g));
    }
    return out;
}

// labels numbered 1, 2, ... in the order they are met (0 stays 0)
inline void Renumber(std::vector<int> & label)
{
    std::unordered_map<int,int> m;
    for(int & l : label) { if(l <= 0) continue; auto it = m.find(l); if(it == m.end()) it = m.insert({l,(int)(m.size()) + 1}).first; l = it->second; }
}

// superpixels (SLIC, Achanta et al. 2012): about n compact regions of similar values; compactness: the weight of the
// distance against the difference of the (standardized) values (10: a superpixel width as half a standard deviation)
inline std::vector<int> SLIC(const std::vector<const Grid *> & bands, int n, double compactness, int iterations)
{
    std::vector<Grid> b = Standardized(bands);
    int w = b[0].w, h = b[0].h;
    size_t nb = b.size();
    double S = std::max(2.0,std::sqrt((double)(w) * h / std::max(1,n)));
    struct C { double r, c; std::vector<double> v; };
    std::vector<C> cs;
    for(double r = S / 2; r < h; r += S) for(double c = S / 2; c < w; c += S)
    {
        int ri = (int)(r), ci = (int)(c);
        C k{(double)(ri),(double)(ci),std::vector<double>(nb)};
        bool ok = true;
        for(size_t q = 0; q < nb; q++) { k.v[q] = b[q].At(ri,ci); if(std::isnan(k.v[q])) ok = false; }
        if(ok) cs.push_back(k);
    }
    std::vector<int> label(b[0].N(),-1);
    std::vector<double> best(b[0].N());
    //(compactness on the scale of OpenCV and scikit-image for colours of 0 to 100, of which a standard deviation is about
    // 20: compactness 10 weighs a superpixel width as half a standard deviation)
    double m2 = (compactness / 20.0) * (compactness / 20.0) / (S * S);
    for(int it = 0; it < iterations && fhgis::Tick((double)(it) / iterations); it++)
    {
        std::fill(best.begin(),best.end(),1e300);
        std::fill(label.begin(),label.end(),-1);
        //(every row on its own core: a cell looks at the centres within 2 S)
        Rows(h,[&](int r)
        {
            for(size_t k = 0; k < cs.size(); k++)
            {
                if(std::fabs(cs[k].r - r) > 2 * S) continue;
                int c0 = std::max(0,(int)(cs[k].c - 2 * S)), c1 = std::min(w - 1,(int)(cs[k].c + 2 * S));
                for(int c = c0; c <= c1; c++)
                {
                    size_t i = (size_t)(r) * w + c;
                    double dv = 0;
                    bool ok = true;
                    for(size_t q = 0; q < nb; q++) { double d = b[q].v[i] - cs[k].v[q]; if(std::isnan(d)) { ok = false; break; } dv += d * d; }
                    if(!ok) continue;
                    double ds = (r - cs[k].r) * (r - cs[k].r) + (c - cs[k].c) * (c - cs[k].c);
                    double D = dv / nb + m2 * ds;
                    if(D < best[i]) { best[i] = D; label[i] = (int)(k); }
                }
            }
        });
        //new centres
        std::vector<C> sum(cs.size(),C{0,0,std::vector<double>(nb,0.0)});
        std::vector<double> cnt(cs.size(),0.0);
        for(int r = 0; r < h; r++) for(int c = 0; c < w; c++)
        {
            int l = label[(size_t)(r) * w + c];
            if(l < 0) continue;
            sum[l].r += r; sum[l].c += c; cnt[l]++;
            for(size_t q = 0; q < nb; q++) sum[l].v[q] += b[q].v[(size_t)(r) * w + c];
        }
        for(size_t k = 0; k < cs.size(); k++) if(cnt[k] > 0) { cs[k].r = sum[k].r / cnt[k]; cs[k].c = sum[k].c / cnt[k]; for(size_t q = 0; q < nb; q++) cs[k].v[q] = sum[k].v[q] / cnt[k]; }
    }
    //connected parts: a part smaller than a quarter of a superpixel joins a neighbour
    std::vector<int> out(label.size(),0);
    int next = 0;
    int minsize = std::max(1,(int)(S * S / 4));
    std::vector<int> stack, part;
    for(int i = 0; i < w * h; i++)
    {
        if(out[(size_t)(i)] != 0 || label[(size_t)(i)] < 0) continue;
        int l = label[(size_t)(i)], adj = 0;
        part.clear();
        stack.push_back(i);
        out[(size_t)(i)] = ++next;
        while(!stack.empty())
        {
            int j = stack.back(); stack.pop_back();
            part.push_back(j);
            int r = j / w, c = j % w;
            const int nb4[4][2] = {{-1,0},{1,0},{0,-1},{0,1}};
            for(auto & d : nb4)
            {
                int rr = r + d[0], cc = c + d[1];
                if(rr < 0 || cc < 0 || rr >= h || cc >= w) continue;
                size_t k = (size_t)(rr) * w + cc;
                if(label[k] == l && out[k] == 0) { out[k] = next; stack.push_back(rr * w + cc); }
                else if(out[k] != 0 && out[k] != next) adj = out[k];
            }
        }
        if((int)(part.size()) < minsize && adj > 0) { for(int j : part) out[(size_t)(j)] = adj; next--; }
    }
    Renumber(out);
    return out;
}

// the watershed (Meyer's flooding): the image is flooded from markers (labels > 0); without markers from the minima
// that are at least depth deeper than their surroundings (h-minima). lines: cells where two basins meet get 0
inline std::vector<int> Watershed(const Grid & img, const std::vector<int> & markers_in, double depth, bool lines)
{
    int w = img.w, h = img.h;
    std::vector<int> label(img.N(),0);
    if(!markers_in.empty()) label = markers_in;
    else
    {
        //(h-minima: a minimum with a basin of at least depth below its spill level: flood every local minimum up to
        // depth above it; the minima that are still separate are the markers)
        Grid f = img;
        for(float & x : f.v) if(!std::isnan(x)) x += (float)(depth);
        //reconstruction by erosion of f over img: every cell as low as a path to a lower cell allows, but not below
        //the image (the lowest cells first; stale entries are skipped)
        Grid rec = f;
        using Item = std::pair<float,int>;
        std::priority_queue<Item,std::vector<Item>,std::greater<Item>> pq;
        for(int i = 0; i < w * h; i++) if(!std::isnan(img.v[(size_t)(i)])) pq.push({rec.v[(size_t)(i)],i});
        while(!pq.empty())
        {
            Item it = pq.top(); pq.pop();
            if(it.first > rec.v[(size_t)(it.second)]) continue;
            int r = it.second / w, c = it.second % w;
            for(int dr = -1; dr <= 1; dr++) for(int dc = -1; dc <= 1; dc++)
            {
                int rr = r + dr, cc = c + dc;
                if(rr < 0 || cc < 0 || rr >= h || cc >= w) continue;
                size_t k = (size_t)(rr) * w + cc;
                if(std::isnan(img.v[k])) continue;
                float nv = std::max(img.v[k],std::min(rec.v[k],it.first));
                if(nv < rec.v[k]) { rec.v[k] = nv; pq.push({nv,(int)(k)}); }
            }
        }
        //markers: the cells where the image is lower than the reconstruction (inside an h-minimum), joined
        int next = 0;
        std::vector<int> stack;
        for(int i = 0; i < w * h; i++)
        {
            size_t ii = (size_t)(i);
            if(label[ii] || std::isnan(img.v[ii]) || !(rec.v[ii] - img.v[ii] >= depth - 1e-6)) continue;
            label[ii] = ++next;
            stack.push_back(i);
            while(!stack.empty())
            {
                int j = stack.back(); stack.pop_back();
                int r = j / w, c = j % w;
                for(int dr = -1; dr <= 1; dr++) for(int dc = -1; dc <= 1; dc++)
                {
                    int rr = r + dr, cc = c + dc;
                    if(rr < 0 || cc < 0 || rr >= h || cc >= w) continue;
                    size_t k = (size_t)(rr) * w + cc;
                    if(!label[k] && !std::isnan(img.v[k]) && rec.v[k] - img.v[k] >= depth - 1e-6) { label[k] = next; stack.push_back(rr * w + cc); }
                }
            }
        }
    }
    //flooding: the lowest cell next to a basin first
    using Item = std::tuple<float,long long,int>;
    std::priority_queue<Item,std::vector<Item>,std::greater<Item>> pq;
    long long order = 0;
    std::vector<char> queued(img.N(),0);
    for(int i = 0; i < w * h; i++) if(label[(size_t)(i)] > 0) { queued[(size_t)(i)] = 1; pq.push({std::isnan(img.v[(size_t)(i)])? 0.0f : img.v[(size_t)(i)],order++,i}); }
    const int LINE = -1;
    while(!pq.empty())
    {
        auto [v,o,i] = pq.top(); pq.pop();
        (void)(o);
        int r = i / w, c = i % w;
        if(label[(size_t)(i)] == 0)
        {
            //(the label of the labelled neighbours; two different: a line)
            int l = 0;
            bool two = false;
            for(int dr = -1; dr <= 1; dr++) for(int dc = -1; dc <= 1; dc++)
            {
                int rr = r + dr, cc = c + dc;
                if(rr < 0 || cc < 0 || rr >= h || cc >= w) continue;
                int q = label[(size_t)(rr) * w + cc];
                if(q > 0) { if(l == 0) l = q; else if(q != l) two = true; }
            }
            label[(size_t)(i)] = (lines && two)? LINE : l;
        }
        if(label[(size_t)(i)] == LINE) continue;
        for(int dr = -1; dr <= 1; dr++) for(int dc = -1; dc <= 1; dc++)
        {
            int rr = r + dr, cc = c + dc;
            if(rr < 0 || cc < 0 || rr >= h || cc >= w) continue;
            size_t k = (size_t)(rr) * w + cc;
            if(queued[k] || std::isnan(img.v[k])) continue;
            queued[k] = 1;
            pq.push({std::max(v,img.v[k]),order++,rr * w + cc});
        }
    }
    for(int & l : label) if(l < 0) l = 0;
    return label;
}

// graph based segmentation (Felzenszwalb and Huttenlocher 2004): neighbours join while their difference is smaller
// than the differences inside the regions plus scale / size; regions smaller than min_size join their neighbour
inline std::vector<int> GraphSegments(const std::vector<const Grid *> & bands, double scale, int min_size)
{
    std::vector<Grid> b = Standardized(bands);
    int w = b[0].w, h = b[0].h;
    size_t nb = b.size();
    struct E { float d; int a, c; };
    std::vector<E> edges;
    edges.reserve((size_t)(w) * h * 4);
    auto diff = [&](int i, int j) -> float {
        double s = 0;
        for(size_t q = 0; q < nb; q++) { double d = b[q].v[(size_t)(i)] - b[q].v[(size_t)(j)]; s += d * d; }
        return (float)(std::sqrt(s));
    };
    for(int r = 0; r < h; r++) for(int c = 0; c < w; c++)
    {
        int i = r * w + c;
        if(std::isnan(b[0].v[(size_t)(i)])) continue;
        const int nb4[4][2] = {{0,1},{1,0},{1,1},{1,-1}};
        for(auto & d : nb4)
        {
            int rr = r + d[0], cc = c + d[1];
            if(rr >= h || cc < 0 || cc >= w) continue;
            int j = rr * w + cc;
            float dd = diff(i,j);
            if(!std::isnan(dd)) edges.push_back({dd,i,j});
        }
    }
    std::sort(edges.begin(),edges.end(),[](const E & x, const E & y){ return x.d < y.d; });
    std::vector<int> parent((size_t)(w) * h), size((size_t)(w) * h,1);
    std::vector<float> thr((size_t)(w) * h,(float)(scale));
    std::iota(parent.begin(),parent.end(),0);
    std::function<int(int)> find = [&](int x) { while(parent[(size_t)(x)] != x) { parent[(size_t)(x)] = parent[(size_t)(parent[(size_t)(x)])]; x = parent[(size_t)(x)]; } return x; };
    for(const E & e : edges)
    {
        int a = find(e.a), c = find(e.c);
        if(a == c) continue;
        if(e.d <= thr[(size_t)(a)] && e.d <= thr[(size_t)(c)])
        {
            if(size[(size_t)(a)] < size[(size_t)(c)]) std::swap(a,c);
            parent[(size_t)(c)] = a;
            size[(size_t)(a)] += size[(size_t)(c)];
            thr[(size_t)(a)] = e.d + (float)(scale / size[(size_t)(a)]);
        }
    }
    for(const E & e : edges)
    {
        int a = find(e.a), c = find(e.c);
        if(a != c && (size[(size_t)(a)] < min_size || size[(size_t)(c)] < min_size))
        {
            if(size[(size_t)(a)] < size[(size_t)(c)]) std::swap(a,c);
            parent[(size_t)(c)] = a;
            size[(size_t)(a)] += size[(size_t)(c)];
        }
    }
    std::vector<int> label((size_t)(w) * h,0);
    for(int i = 0; i < w * h; i++) if(!std::isnan(b[0].v[(size_t)(i)])) label[(size_t)(i)] = find(i) + 1;
    Renumber(label);
    return label;
}

// flood fill (cv::floodFill): from seed cells the region of connected cells whose values differ at most tolerance
// from the value of the seed (fixed) or from the neighbour they are reached from (floating); every seed its label
inline std::vector<int> FloodFill(const std::vector<const Grid *> & bands, const std::vector<std::pair<int,int>> & seeds, double tolerance, bool floating, bool diagonal)
{
    int w = bands[0]->w, h = bands[0]->h;
    size_t nb = bands.size();
    std::vector<int> label((size_t)(w) * h,0);
    auto dist = [&](size_t i, const std::vector<double> & ref) {
        double s = 0;
        for(size_t q = 0; q < nb; q++) { double d = bands[q]->v[i] - ref[q]; s += d * d; }
        return std::sqrt(s);
    };
    std::vector<int> stack;
    int id = 0;
    for(auto & sd : seeds)
    {
        id++;
        int r0 = sd.first, c0 = sd.second;
        if(r0 < 0 || c0 < 0 || r0 >= h || c0 >= w) continue;
        size_t i0 = (size_t)(r0) * w + c0;
        if(label[i0] != 0 || std::isnan(bands[0]->v[i0])) continue;
        std::vector<double> ref(nb);
        for(size_t q = 0; q < nb; q++) ref[q] = bands[q]->v[i0];
        label[i0] = id;
        stack.push_back((int)(i0));
        while(!stack.empty())
        {
            int j = stack.back(); stack.pop_back();
            int r = j / w, c = j % w;
            std::vector<double> from = ref;
            if(floating) for(size_t q = 0; q < nb; q++) from[q] = bands[q]->v[(size_t)(j)];
            for(int dr = -1; dr <= 1; dr++) for(int dc = -1; dc <= 1; dc++)
            {
                if((!dr && !dc) || (!diagonal && dr && dc)) continue;
                int rr = r + dr, cc = c + dc;
                if(rr < 0 || cc < 0 || rr >= h || cc >= w) continue;
                size_t k = (size_t)(rr) * w + cc;
                if(label[k] != 0 || std::isnan(bands[0]->v[k])) continue;
                double d = dist(k,from);
                if(std::isnan(d) || d > tolerance) continue;
                label[k] = id;
                stack.push_back(rr * w + cc);
            }
        }
    }
    return label;
}

// the spectral angle mapper: the angle between the spectrum of a cell and the reference spectra (independent of the
// brightness); the class of the smallest angle, 0 when it is larger than max_angle (degrees)
inline void SpectralAngle(const std::vector<const Grid *> & bands, const std::vector<std::vector<double>> & refs, double max_angle, std::vector<int> & cls, Grid & angle)
{
    int w = bands[0]->w, h = bands[0]->h;
    size_t nb = bands.size();
    cls.assign((size_t)(w) * h,0);
    angle = Grid(w,h,NaNf);
    std::vector<double> rn(refs.size());
    for(size_t k = 0; k < refs.size(); k++) { double s = 0; for(double x : refs[k]) s += x * x; rn[k] = std::sqrt(s); }
    Rows(h,[&](int r)
    {
        for(int c = 0; c < w; c++)
        {
            size_t i = (size_t)(r) * w + c;
            double n = 0;
            bool ok = true;
            for(size_t q = 0; q < nb; q++) { double x = bands[q]->v[i]; if(std::isnan(x)) { ok = false; break; } n += x * x; }
            if(!ok || n <= 0) continue;
            n = std::sqrt(n);
            double best = 1e300;
            int bk = 0;
            for(size_t k = 0; k < refs.size(); k++)
            {
                if(rn[k] <= 0) continue;
                double dot = 0;
                for(size_t q = 0; q < nb; q++) dot += bands[q]->v[i] * refs[k][q];
                double a = std::acos(std::clamp(dot / (n * rn[k]),-1.0,1.0)) * 180.0 / PI;
                if(a < best) { best = a; bk = (int)(k) + 1; }
            }
            angle.v[i] = (float)(best);
            cls[i] = best <= max_angle? bk : 0;
        }
    });
}

} // namespace fhfilt

// --- the tools -------------------------------------------------------------------------------------------------------

#include "fhinterpolation.h"
#include "../algorithms/rasteralgorithms/datafill.h"
#include "fhkernel.h"
#include "fhstream.h"

namespace fhfilt
{

// --- the filters as kernels (gpu=auto|on: on the GPU; without one on all cores; see fhkernel.h) ------------------------
// (missing cells are left out of the weights as on the CPU; at the edges of the map the kernel repeats the edge cells)

inline std::string KernelNum(double v) { char b[48]; std::snprintf(b,sizeof(b),"%.9g",v); return b; }
inline GeoMapf * RunKernelMap(const std::string & code, const GeoMapf * m, const std::string & gpu, std::string & err, int iterations = 0)
{
    std::map<std::string,std::string> o = {{"gpu",gpu}};
    if(iterations > 0) o["iterations"] = std::to_string(iterations);
    FHKernelResult r = FHRunKernel(code,{m},{"a"},o);
    if(!r.error.empty()) { err = r.error; for(GeoMapf * x : r.maps) delete x; return nullptr; }
    GeoMapf * out = nullptr;
    for(size_t i = 0; i < r.names.size(); i++) { if(r.names[i] == "out" || (r.names[i] == "a" && out == nullptr)) { if(out) delete out; out = r.maps[i]; r.maps[i] = nullptr; } }
    for(GeoMapf * x : r.maps) delete x;
    if(out == nullptr) err = "the kernel made no map";
    return out;
}
// a separable sum of weights along x (horizontal) or y
inline std::string KernelPass(const std::vector<double> & w, int r, bool horizontal, const std::string & src)
{
    std::string sv, sw;
    for(int k = -r; k <= r; k++)
    {
        std::string at = src + (horizontal? "[" + std::to_string(k) + ",0]" : "[0," + std::to_string(k) + "]");
        std::string wk = KernelNum(w[(size_t)(k + r)]);
        sv += (sv.empty()? "" : " + ") + wk + " * fill(" + at + ",0)";
        sw += std::string(sw.empty()? "" : " + ") + "(ismv(" + at + ") ? 0 : " + wk + ")";
    }
    return "(" + sv + ") / max(" + sw + ",1e-30)";
}
inline GeoMapf * KernelSeparable(const GeoMapf * m, const std::vector<double> & w, int r, const std::string & gpu, std::string & err)
{
    GeoMapf * h = RunKernelMap("out = ismv(a) ? mv : " + KernelPass(w,r,true,"a"),m,gpu,err);
    if(h == nullptr) return nullptr;
    GeoMapf * v = RunKernelMap("out = ismv(a) ? mv : " + KernelPass(w,r,false,"a"),h,gpu,err);
    delete h;
    return v;
}
inline GeoMapf * KernelGaussian(const GeoMapf * m, double sigma, const std::string & gpu, std::string & err)
{
    int r = std::max(1,(int)(std::ceil(3.0 * sigma)));
    std::vector<double> w;
    for(int k = -r; k <= r; k++) w.push_back(std::exp(-0.5 * k * k / (sigma * sigma)));
    return KernelSeparable(m,w,r,gpu,err);
}
inline GeoMapf * KernelBox(const GeoMapf * m, int r, const std::string & gpu, std::string & err)
{
    return KernelSeparable(m,std::vector<double>((size_t)(2 * r + 1),1.0),r,gpu,err);
}
inline GeoMapf * KernelBilateral(const GeoMapf * m, double ss, double sr, int r, const std::string & gpu, std::string & err)
{
    std::string sv, sw;
    for(int dy = -r; dy <= r; dy++) for(int dx = -r; dx <= r; dx++)
    {
        if(dx * dx + dy * dy > r * r + r) continue;
        std::string at = "a[" + std::to_string(dx) + "," + std::to_string(dy) + "]";
        std::string ws = KernelNum(std::exp(-0.5 * (dx * dx + dy * dy) / (ss * ss)));
        std::string wk = "(ismv(" + at + ") ? 0 : " + ws + " * exp(-(" + at + " - a) * (" + at + " - a) * " + KernelNum(0.5 / (sr * sr)) + "))";
        sv += (sv.empty()? "" : " + ") + wk + " * fill(" + at + ",0)";
        sw += (sw.empty()? "" : " + ") + wk;
    }
    return RunKernelMap("out = ismv(a) ? mv : (" + sv + ") / max(" + sw + ",1e-30)",m,gpu,err);
}
inline GeoMapf * KernelDiffusion(const GeoMapf * m, int iterations, double kappa, double lambda, bool exponential, const std::string & gpu, std::string & err)
{
    //(Perona-Malik with 4 neighbours; a missing neighbour has no flux)
    std::string k = KernelNum(std::max(1e-12,kappa));
    const char * nb[4] = {"a[1,0]","a[-1,0]","a[0,1]","a[0,-1]"};
    std::string sum;
    for(int i = 0; i < 4; i++)
    {
        std::string d = "(fill(" + std::string(nb[i]) + ",a) - a)";
        std::string t = "(" + d + " / " + k + ")";
        std::string gi = exponential? "exp(-" + t + " * " + t + ")" : "1 / (1 + " + t + " * " + t + ")";
        sum += (sum.empty()? "" : " + ") + gi + " * " + d;
    }
    std::string code = "a = ismv(a) ? mv : a + " + KernelNum(lambda) + " * (" + sum + ")";
    return RunKernelMap(code,m,gpu,err,std::max(1,iterations));
}

} // namespace fhfilt

namespace fhfilt
{

// the bands of a tool: map (and map2, map3), or the names in bands
inline std::vector<const GeoMapf *> BandsOf(ToolContext & ctx, std::string & err)
{
    std::vector<const GeoMapf *> b;
    if(GeoMapf * m = ctx.args.GetData<GeoMapf>("map"))
    {
        b.push_back(m);
        for(const char * n : {"map2","map3"}) if(GeoMapf * x = ctx.args.GetData<GeoMapf>(n)) b.push_back(x);
    }else
    {
        b = fhgis::MapsOfNames(ctx.args.GetText("bands",""),err);
    }
    if(b.empty() && err.empty()) err = "Give a map or bands";
    for(const GeoMapf * m : b) if(m != nullptr && !fhgis::SameGrid(m,b[0])) { err = "The bands need the same rows and columns"; break; }
    return b;
}
inline std::vector<Grid> GridsOf(const std::vector<const GeoMapf *> & b) { std::vector<Grid> g; for(const GeoMapf * m : b) g.push_back(FromMap(m)); return g; }
inline std::vector<const Grid *> Ptrs(const std::vector<Grid> & g) { std::vector<const Grid *> p; for(const Grid & x : g) p.push_back(&x); return p; }

inline GeoMapf * LabelMap(const std::vector<int> & label, const GeoMapf * like)
{
    GeoMapf * m = fhgis::NewMV(like);
    int w = like->nrCols();
    for(size_t i = 0; i < label.size(); i++) if(label[i] > 0) m->data[(int)(i / w)][(int)(i % w)] = (float)(label[i]);
    return m;
}
// a point of a grid (column, row) in the coordinates of the map
inline fhgis::XY MapXY(const GeoMapf * m, const Pt & p) { return {m->west() + p.first * m->cellSizeX(),m->north() + p.second * m->cellSizeY()}; }
// a binary map: only 0 and 1 (and missing)
inline bool IsBinary(const Grid & g)
{
    for(float x : g.v) if(!std::isnan(x) && x != 0.0f && x != 1.0f) return false;
    return true;
}

} // namespace fhfilt

// (defined in fhimagefilters.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterImageFilterTools();

#endif // FHIMAGEFILTERS_H
