#ifndef FHPATCHMATCH_H
#define FHPATCHMATCH_H

/*
 * PatchMatch (Barnes et al. 2009): for every patch of an image the most similar patch of another image (or of the same
 * image), found by random search and propagation of good matches to the neighbours. As tools:
 *  - InpaintPatches: gaps (missing cells, or a mask) filled with texture from the rest of the map (patch based, as
 *    Wexler et al. 2007: the matches of the patches around a gap vote for its cells, coarse to fine), so that roads,
 *    fields and rivers continue into the gap instead of being blurred
 *  - PatchDisplacement: the shift of every cell between two images (before and after: the motion of a landslide or a
 *    glacier, the offset of two images), from the best match of its patch (zero mean normalized patches, so a change of
 *    light does not count), with the similarity of the match
 */

#include <vector>
#include <cmath>
#include <random>
#include <limits>
#include <algorithm>
#include "fhgisutil.h"

namespace fhpm
{

// a single band image with missing values (NaN)
struct Image
{
    int w = 0, h = 0;
    std::vector<float> v;
    float At(int x, int y) const { return v[(size_t)(y) * w + x]; }
    float & At(int x, int y) { return v[(size_t)(y) * w + x]; }
};

// the nearest neighbour field: for every cell of A the offset of the best patch of B and its cost
struct Field
{
    int w = 0, h = 0;
    std::vector<int> bx, by;
    std::vector<float> cost;
};

// the cost of the patch at (ax, ay) of A against (bx, by) of B (r: the half size); hole: cells of A that are not
// known (not counted); skip: patches of B over unknown cells cost infinity. normalized: zero mean and unit variance
inline float Cost(const Image & A, int ax, int ay, const Image & B, int bx, int by, int r, const std::vector<char> * holeA, const std::vector<char> * holeB, float best, bool normalized)
{
    double s = 0, n = 0;
    if(normalized)
    {
        double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0;
        for(int dy = -r; dy <= r; dy++) for(int dx = -r; dx <= r; dx++)
        {
            int x0 = ax + dx, y0 = ay + dy, x1 = bx + dx, y1 = by + dy;
            if(x0 < 0 || y0 < 0 || x0 >= A.w || y0 >= A.h || x1 < 0 || y1 < 0 || x1 >= B.w || y1 >= B.h) continue;
            float a = A.At(x0,y0), b = B.At(x1,y1);
            if(!std::isfinite(a) || !std::isfinite(b)) continue;
            sa += a; sb += b; saa += a * a; sbb += b * b; sab += a * b; n++;
        }
        if(n < (2 * r + 1) * (2 * r + 1) * 0.5) return std::numeric_limits<float>::infinity();
        double va = saa - sa * sa / n, vb = sbb - sb * sb / n;
        if(va <= 1e-12 || vb <= 1e-12) return 1.0f;
        double ncc = (sab - sa * sb / n) / std::sqrt(va * vb);
        return (float)(1.0 - ncc);
    }
    for(int dy = -r; dy <= r; dy++) for(int dx = -r; dx <= r; dx++)
    {
        int x0 = ax + dx, y0 = ay + dy, x1 = bx + dx, y1 = by + dy;
        if(x1 < 0 || y1 < 0 || x1 >= B.w || y1 >= B.h) return std::numeric_limits<float>::infinity();
        if(holeB && (*holeB)[(size_t)(y1) * B.w + x1]) return std::numeric_limits<float>::infinity();
        if(x0 < 0 || y0 < 0 || x0 >= A.w || y0 >= A.h) continue;
        if(holeA && (*holeA)[(size_t)(y0) * A.w + x0]) continue;
        float a = A.At(x0,y0), b = B.At(x1,y1);
        if(!std::isfinite(a) || !std::isfinite(b)) continue;
        s += (double)(a - b) * (a - b);
        n++;
        if(s > (double)(best) * (2 * r + 1) * (2 * r + 1)) return std::numeric_limits<float>::infinity();
    }
    return n > 0? (float)(s / n) : std::numeric_limits<float>::infinity();
}

// PatchMatch iterations on a field; valid(bx, by): a candidate may be used; max_shift (cells, 0: any)
inline void Match(const Image & A, const Image & B, Field & f, int r, int iterations, unsigned seed, const std::vector<char> * holeA, const std::vector<char> * holeB,
                  bool normalized, int max_shift, const std::vector<char> * todo = nullptr)
{
    std::mt19937 rng(seed);
    int W = A.w, H = A.h;
    auto ok = [&](int x, int y, int bx, int by)
    {
        if(bx < r || by < r || bx >= B.w - r || by >= B.h - r) return false;
        if(max_shift > 0 && (std::abs(bx - x) > max_shift || std::abs(by - y) > max_shift)) return false;
        return true;
    };
    auto improve = [&](int x, int y, int bx, int by)
    {
        if(!ok(x,y,bx,by)) return;
        size_t i = (size_t)(y) * W + x;
        float c = Cost(A,x,y,B,bx,by,r,holeA,holeB,f.cost[i],normalized);
        if(c < f.cost[i]) { f.cost[i] = c; f.bx[i] = bx; f.by[i] = by; }
    };
    for(int it = 0; it < iterations; it++)
    {
        bool fwd = it % 2 == 0;
        int x0 = fwd? 0 : W - 1, x1 = fwd? W : -1, step = fwd? 1 : -1;
        int y0 = fwd? 0 : H - 1, y1 = fwd? H : -1;
        for(int y = y0; y != y1; y += step) for(int x = x0; x != x1; x += step)
        {
            size_t i = (size_t)(y) * W + x;
            if(todo && !(*todo)[i]) continue;
            //propagation: the match of the neighbour, shifted
            int px = x - step, py = y - step;
            if(px >= 0 && px < W) { size_t j = (size_t)(y) * W + px; improve(x,y,f.bx[j] + step,f.by[j]); }
            if(py >= 0 && py < H) { size_t j = (size_t)(py) * W + x; improve(x,y,f.bx[j],f.by[j] + step); }
            //random search around the best, in halving windows
            int rad = max_shift > 0? max_shift : std::max(B.w,B.h);
            while(rad >= 1)
            {
                std::uniform_int_distribution<int> U(-rad,rad);
                improve(x,y,f.bx[i] + U(rng),f.by[i] + U(rng));
                rad /= 2;
            }
        }
        if(!fhgis::Tick(0.0)) return;
    }
}

inline Field Init(const Image & A, const Image & B, int r, unsigned seed, int max_shift, const std::vector<char> * holeB)
{
    Field f;
    f.w = A.w; f.h = A.h;
    size_t n = (size_t)(A.w) * A.h;
    f.bx.resize(n); f.by.resize(n);
    f.cost.assign(n,std::numeric_limits<float>::infinity());
    std::mt19937 rng(seed);
    for(int y = 0; y < A.h; y++) for(int x = 0; x < A.w; x++)
    {
        size_t i = (size_t)(y) * A.w + x;
        if(max_shift > 0) { f.bx[i] = std::max(r,std::min(B.w - 1 - r,x)); f.by[i] = std::max(r,std::min(B.h - 1 - r,y)); }
        else
        {
            for(int t = 0; t < 20; t++)
            {
                int bx = std::uniform_int_distribution<int>(r,std::max(r,B.w - 1 - r))(rng), by = std::uniform_int_distribution<int>(r,std::max(r,B.h - 1 - r))(rng);
                f.bx[i] = bx; f.by[i] = by;
                if(!holeB || !(*holeB)[(size_t)(by) * B.w + bx]) break;
            }
        }
    }
    return f;
}

// half the size (mean of the known cells), and the hole at half size (any cell of the hole)
inline Image Down(const Image & a, const std::vector<char> & hole, std::vector<char> & h2)
{
    Image b;
    b.w = (a.w + 1) / 2; b.h = (a.h + 1) / 2;
    b.v.assign((size_t)(b.w) * b.h,NAN);
    h2.assign(b.v.size(),0);
    for(int y = 0; y < b.h; y++) for(int x = 0; x < b.w; x++)
    {
        double s = 0; int n = 0; bool hl = false;
        for(int dy = 0; dy < 2; dy++) for(int dx = 0; dx < 2; dx++)
        {
            int xx = 2 * x + dx, yy = 2 * y + dy;
            if(xx >= a.w || yy >= a.h) continue;
            size_t i = (size_t)(yy) * a.w + xx;
            if(hole[i]) { hl = true; continue; }
            if(std::isfinite(a.v[i])) { s += a.v[i]; n++; }
        }
        size_t j = (size_t)(y) * b.w + x;
        h2[j] = hl;
        if(n > 0) b.v[j] = (float)(s / n);
    }
    return b;
}

// fills the hole of an image from the rest of it (coarse to fine; at the coarsest level a smooth first guess)
inline bool Inpaint(Image & img, const std::vector<char> & hole, int r, int iterations, int levels, unsigned seed, std::string & err)
{
    size_t holes = 0;
    for(char h : hole) holes += h != 0;
    if(holes == 0) return true;
    if(holes == hole.size()) { err = "Everything is a gap: nothing to fill from"; return false; }
    //(the variance of the known values: the scale of the costs of patches)
    double gm = 0, gq = 0, gn = 0;
    for(size_t i = 0; i < hole.size(); i++) if(!hole[i] && std::isfinite(img.v[i])) { gm += img.v[i]; gq += (double)(img.v[i]) * img.v[i]; gn++; }
    double gv = gn > 1? std::max(1e-12,gq / gn - (gm / gn) * (gm / gn)) : 1.0;
    //the pyramid
    std::vector<Image> pyr = {img};
    std::vector<std::vector<char>> hp = {hole};
    while((int)(pyr.size()) < levels && pyr.back().w > 8 * r && pyr.back().h > 8 * r)
    {
        std::vector<char> h2;
        pyr.push_back(Down(pyr.back(),hp.back(),h2));
        hp.push_back(h2);
    }
    //(the coarsest level: the holes filled by diffusion as a start)
    {
        Image & c = pyr.back();
        std::vector<char> & h = hp.back();
        double mean = 0; int n = 0;
        for(size_t i = 0; i < c.v.size(); i++) if(!h[i] && std::isfinite(c.v[i])) { mean += c.v[i]; n++; }
        mean = n? mean / n : 0;
        for(size_t i = 0; i < c.v.size(); i++) if(h[i] || !std::isfinite(c.v[i])) c.v[i] = (float)(mean);
        for(int it = 0; it < 200; it++) for(int y = 0; y < c.h; y++) for(int x = 0; x < c.w; x++)
        {
            size_t i = (size_t)(y) * c.w + x;
            if(!h[i]) continue;
            double s = 0; int m = 0;
            if(x > 0) { s += c.v[i - 1]; m++; } if(x + 1 < c.w) { s += c.v[i + 1]; m++; }
            if(y > 0) { s += c.v[i - (size_t)(c.w)]; m++; } if(y + 1 < c.h) { s += c.v[i + (size_t)(c.w)]; m++; }
            c.v[i] = (float)(s / m);
        }
    }
    for(int L = (int)(pyr.size()) - 1; L >= 0; L--)
    {
        Image & cur = pyr[(size_t)(L)];
        std::vector<char> & h = hp[(size_t)(L)];
        //(the cells near the hole are matched: their patches overlap it)
        std::vector<char> todo(h.size(),0);
        for(int y = 0; y < cur.h; y++) for(int x = 0; x < cur.w; x++)
        {
            if(!h[(size_t)(y) * cur.w + x]) continue;
            for(int dy = -r; dy <= r; dy++) for(int dx = -r; dx <= r; dx++)
            {
                int xx = x + dx, yy = y + dy;
                if(xx >= 0 && yy >= 0 && xx < cur.w && yy < cur.h) todo[(size_t)(yy) * cur.w + xx] = 1;
            }
        }
        //(the patches to copy from: not over the hole)
        std::vector<char> forbidden(h.size(),0);
        for(size_t i = 0; i < h.size(); i++) forbidden[i] = h[i] || !std::isfinite(cur.v[i]);
        //(the source: a copy without the hole)
        for(int em = 0; em < 3; em++)
        {
            Image src = cur;
            Field f = Init(cur,src,r,seed + (unsigned)(L) * 7 + (unsigned)(em),0,&forbidden);
            Match(cur,src,f,r,iterations,seed + 13 * (unsigned)(L) + (unsigned)(em),nullptr,&forbidden,false,0,&todo);
            //voting: every patch near the hole adds its source to the cells of the hole it covers (weighted by its cost)
            std::vector<double> acc(h.size(),0.0), wsum(h.size(),0.0);
            for(int y = 0; y < cur.h; y++) for(int x = 0; x < cur.w; x++)
            {
                size_t i = (size_t)(y) * cur.w + x;
                if(!todo[i] || !std::isfinite(f.cost[i])) continue;
                double w = std::exp(-f.cost[i] / (0.2 * gv));
                if(!(w > 1e-12)) w = 1e-12;
                for(int dy = -r; dy <= r; dy++) for(int dx = -r; dx <= r; dx++)
                {
                    int xx = x + dx, yy = y + dy, sx = f.bx[i] + dx, sy = f.by[i] + dy;
                    if(xx < 0 || yy < 0 || xx >= cur.w || yy >= cur.h || sx < 0 || sy < 0 || sx >= src.w || sy >= src.h) continue;
                    size_t j = (size_t)(yy) * cur.w + xx;
                    if(!h[j]) continue;
                    float sv = src.At(sx,sy);
                    if(!std::isfinite(sv)) continue;
                    acc[j] += w * sv;
                    wsum[j] += w;
                }
            }
            for(size_t j = 0; j < h.size(); j++) if(h[j] && wsum[j] > 0) cur.v[j] = (float)(acc[j] / wsum[j]);
            if(!fhgis::Tick(0.0)) { err = "Cancelled"; return false; }
        }
        //(up to the next finer level: the filled cells of the hole as its first guess)
        if(L > 0)
        {
            Image & fine = pyr[(size_t)(L - 1)];
            std::vector<char> & fh = hp[(size_t)(L - 1)];
            for(int y = 0; y < fine.h; y++) for(int x = 0; x < fine.w; x++)
            {
                size_t i = (size_t)(y) * fine.w + x;
                if(fh[i] || !std::isfinite(fine.v[i])) fine.v[i] = cur.At(std::min(cur.w - 1,x / 2),std::min(cur.h - 1,y / 2));
            }
        }
    }
    img = pyr[0];
    return true;
}

} // namespace fhpm

// (defined in fhpatchmatch.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterPatchMatchTools();

#endif // FHPATCHMATCH_H
