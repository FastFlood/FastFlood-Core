#ifndef FHVECTORFIGURE_H
#define FHVECTORFIGURE_H

/*
 * The geometry of vector styles for figures (export as an image, PDF or SVG), in pixels of the figure (y down):
 *  - Dashes: the dashes of a line (pattern: pixels on, off, on, off), continuing along the line as on the map
 *  - PatternOf: the lines (hatch, cross) or dots of a fill pattern inside polygons (rings, even-odd), as the map draws
 *    them (the same spacing and angle; lines where the distance along the angle is a multiple of the spacing)
 *  - FillRings: polygons with holes (rings, even-odd) filled into an RGBA image, smooth at the edges (4 x 4 samples)
 * No dependencies other than the standard library, so it is tested without a window.
 */

#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace fhvfig
{

struct Pt
{
    float x = 0.0f, y = 0.0f;
};
using Ring = std::vector<Pt>;

inline Pt Lerp(const Pt & a, const Pt & b, float t) { return Pt{a.x + (b.x - a.x) * t,a.y + (b.y - a.y) * t}; }

// the dashes of a line; pattern: lengths on and off (pixels; empty: the whole line)
inline std::vector<std::vector<Pt>> Dashes(const std::vector<Pt> & line, bool closed, const std::vector<float> & pattern)
{
    std::vector<std::vector<Pt>> out;
    std::vector<Pt> pts = line;
    if(closed && line.size() > 2) pts.push_back(line[0]);
    if(pts.size() < 2) return out;
    float total = 0.0f;
    for(float p : pattern) total += std::max(0.0f,p);
    if(pattern.empty() || total <= 0.0f)
    {
        out.push_back(pts);
        return out;
    }
    size_t k = 0;
    bool on = true;
    float left = std::max(0.01f,pattern[0]);
    std::vector<Pt> cur = {pts[0]};
    for(size_t i = 1; i < pts.size(); i++)
    {
        const Pt & a = pts[i - 1];
        const Pt & b = pts[i];
        float len = std::hypot(b.x - a.x,b.y - a.y);
        float t = 0.0f;
        while(len - t > left)
        {
            t += left;
            Pt p = Lerp(a,b,len > 0.0f? t / len : 0.0f);
            if(on)
            {
                cur.push_back(p);
                if(cur.size() > 1) out.push_back(cur);
                cur.clear();
            }else
            {
                cur = {p};
            }
            on = !on;
            k = (k + 1) % pattern.size();
            left = std::max(0.01f,pattern[k]);
        }
        left -= len - t;
        if(on) cur.push_back(b);
    }
    if(on && cur.size() > 1) out.push_back(cur);
    return out;
}

// the parts of a pattern inside polygons
struct Pattern
{
    std::vector<std::pair<Pt,Pt>> lines;
    std::vector<Pt> dots;
};

// the crossings of the rings with the line u = c, where u = p . d (d a unit direction), as positions v = p . n along
// the line (n the normal of d), sorted
inline void Crossings(const std::vector<Ring> & rings, Pt d, Pt n, float c, std::vector<float> & vs)
{
    vs.clear();
    for(const Ring & r : rings)
    {
        size_t m = r.size();
        for(size_t i = 0; i < m; i++)
        {
            const Pt & a = r[i];
            const Pt & b = r[(i + 1) % m];
            float ua = a.x * d.x + a.y * d.y, ub = b.x * d.x + b.y * d.y;
            //(half open, so a vertex on the line counts once)
            if((ua <= c && c < ub) || (ub <= c && c < ua))
            {
                float va = a.x * n.x + a.y * n.y, vb = b.x * n.x + b.y * n.y;
                vs.push_back(va + (c - ua) / (ub - ua) * (vb - va));
            }
        }
    }
    std::sort(vs.begin(),vs.end());
}

// kind: 1 hatch, 2 cross hatch, 3 dots; spacing (pixels); angle (degrees, as on the map: y up)
inline Pattern PatternOf(const std::vector<Ring> & rings, int kind, float spacing, float angle_deg, size_t max_parts = 2000000)
{
    Pattern pat;
    spacing = std::max(1.0f,spacing);
    float a = angle_deg * 3.14159265f / 180.0f;
    auto run = [&](float ang, bool dots)
    {
        //(the map: u = q . (cos a, sin a) with q = (x, y up); here y is down)
        Pt d{std::cos(ang),-std::sin(ang)};
        Pt n{-d.y,d.x};
        float umin = 1e30f, umax = -1e30f;
        for(const Ring & r : rings) for(const Pt & p : r) { float u = p.x * d.x + p.y * d.y; umin = std::min(umin,u); umax = std::max(umax,u); }
        if(umin > umax) return;
        float off = dots? 0.5f : 0.0f;
        long k0 = (long)(std::floor(umin / spacing - off)), k1 = (long)(std::ceil(umax / spacing - off));
        std::vector<float> vs;
        for(long k = k0; k <= k1; k++)
        {
            if(pat.lines.size() + pat.dots.size() > max_parts) return;
            float c = (k + off) * spacing;
            Crossings(rings,d,n,c,vs);
            for(size_t i = 0; i + 1 < vs.size(); i += 2)
            {
                float v0 = vs[i], v1 = vs[i + 1];
                if(!dots)
                {
                    pat.lines.push_back({Pt{c * d.x + v0 * n.x,c * d.y + v0 * n.y},Pt{c * d.x + v1 * n.x,c * d.y + v1 * n.y}});
                    continue;
                }
                long j0 = (long)(std::ceil(v0 / spacing - 0.5f)), j1 = (long)(std::floor(v1 / spacing - 0.5f));
                for(long j = j0; j <= j1 && pat.dots.size() <= max_parts; j++)
                {
                    float v = (j + 0.5f) * spacing;
                    pat.dots.push_back(Pt{c * d.x + v * n.x,c * d.y + v * n.y});
                }
            }
        }
    };
    if(kind == 1 || kind == 2) run(a,false);
    if(kind == 2) run(a + 1.5707963f,false);
    if(kind == 3) run(a,true);
    return pat;
}

// fills polygons (rings, even-odd) with a color (r, g, b, a from 0 to 1) over an image of premultiplied RGBA bytes of
// w x h pixels whose top left is at (x0, y0) of the figure
inline void FillRings(std::vector<uint8_t> & rgba, int w, int h, int x0, int y0, const std::vector<Ring> & rings, const float color[4])
{
    const int S = 4;
    struct Edge { float xa, ya, xb, yb; };
    std::vector<Edge> edges;
    float ymin = 1e30f, ymax = -1e30f, xmin = 1e30f, xmax = -1e30f;
    for(const Ring & r : rings)
    {
        size_t m = r.size();
        if(m < 3) continue;
        for(size_t i = 0; i < m; i++)
        {
            Pt a = r[i], b = r[(i + 1) % m];
            a.x -= (float)(x0); a.y -= (float)(y0); b.x -= (float)(x0); b.y -= (float)(y0);
            if(a.y == b.y || !std::isfinite(a.x + a.y + b.x + b.y)) continue;
            if(a.y > b.y) std::swap(a,b);
            edges.push_back({a.x,a.y,b.x,b.y});
            ymin = std::min(ymin,a.y); ymax = std::max(ymax,b.y);
            xmin = std::min({xmin,a.x,b.x}); xmax = std::max({xmax,a.x,b.x});
        }
    }
    if(edges.empty() || color[3] <= 0.0f) return;
    int r0 = std::max(0,(int)(std::floor(ymin))), r1 = std::min(h - 1,(int)(std::ceil(ymax)));
    int c0 = std::max(0,(int)(std::floor(xmin))), c1 = std::min(w - 1,(int)(std::ceil(xmax)));
    if(r0 > r1 || c0 > c1) return;
    //the edges by the row where they start; the active ones per row
    std::sort(edges.begin(),edges.end(),[](const Edge & a, const Edge & b){ return a.ya < b.ya; });
    size_t next = 0;
    std::vector<const Edge *> active;
    std::vector<float> cov((size_t)(c1 - c0 + 2),0.0f), xs;
    for(int r = r0; r <= r1; r++)
    {
        while(next < edges.size() && edges[next].ya < (float)(r + 1)) active.push_back(&edges[next++]);
        active.erase(std::remove_if(active.begin(),active.end(),[&](const Edge * e){ return e->yb <= (float)(r); }),active.end());
        if(active.empty()) continue;
        std::fill(cov.begin(),cov.end(),0.0f);
        bool any = false;
        for(int s = 0; s < S; s++)
        {
            float sy = (float)(r) + (s + 0.5f) / S;
            xs.clear();
            for(const Edge * e : active)
            {
                if(sy >= e->ya && sy < e->yb) xs.push_back(e->xa + (sy - e->ya) / (e->yb - e->ya) * (e->xb - e->xa));
            }
            std::sort(xs.begin(),xs.end());
            for(size_t i = 0; i + 1 < xs.size(); i += 2)
            {
                float a = std::max(xs[i],(float)(c0)), b = std::min(xs[i + 1],(float)(c1 + 1));
                if(b <= a) continue;
                any = true;
                int ia = (int)(a), ib = (int)(b);
                const float f = 1.0f / S;
                if(ia == ib) { cov[(size_t)(ia - c0)] += (b - a) * f; continue; }
                cov[(size_t)(ia - c0)] += ((float)(ia + 1) - a) * f;
                for(int x = ia + 1; x < ib; x++) cov[(size_t)(x - c0)] += f;
                if(ib <= c1) cov[(size_t)(ib - c0)] += (b - (float)(ib)) * f;
            }
        }
        if(!any) continue;
        uint8_t * row = &rgba[(size_t)(r) * w * 4];
        for(int x = c0; x <= c1; x++)
        {
            float a = std::min(1.0f,cov[(size_t)(x - c0)]) * color[3];
            if(a <= 0.0f) continue;
            uint8_t * p = row + (size_t)(x) * 4;
            for(int k = 0; k < 3; k++) p[k] = (uint8_t)(std::lround(color[k] * a * 255.0f + p[k] * (1.0f - a)));
            p[3] = (uint8_t)(std::lround(a * 255.0f + p[3] * (1.0f - a)));
        }
    }
}

// premultiplied to straight RGBA (for textures and image files)
inline void Unpremultiply(std::vector<uint8_t> & rgba)
{
    for(size_t i = 0; i + 3 < rgba.size(); i += 4)
    {
        int a = rgba[i + 3];
        if(a == 0 || a == 255) continue;
        for(int k = 0; k < 3; k++) rgba[i + k] = (uint8_t)(std::min(255,(rgba[i + k] * 255 + a / 2) / a));
    }
}

} // namespace fhvfig

#endif // FHVECTORFIGURE_H
