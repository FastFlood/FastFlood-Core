#ifndef FHTERRAININPAINT_H
#define FHTERRAININPAINT_H

/*
 * Gaps of an elevation model filled so that water still flows (InpaintTerrain): the texture of the terrain from the
 * rest of the map (PatchMatch, fhpatchmatch.h), on a surface that drains, with the channels that run into a gap carried
 * on through it.
 *  1. the reference: the slopes around a gap continued into it (biharmonic, fhimagefilters.h), then raised where it
 *     would hold water, so every cell of a gap has a way down to its edge (a priority flood from the edge, lowest first)
 *  2. the texture: what the terrain has beyond its smooth form (the elevation minus a smoothed elevation) filled into
 *     the gap by PatchMatch from the rest of the map, and added to the reference
 *  3. the channels: where a channel (a flow accumulation above a threshold) runs into a gap, its path is followed down
 *     through the gap (steepest descent on the drained surface) and carved with a falling bed from where it enters to
 *     where it leaves, a few cells wide
 *  4. no new depressions: the gaps are flooded from their edge once more and every pit deeper than a tolerance is
 *     raised to where it spills; hills and ridges of the texture stay, only hollows that would hold water go
 * The known cells are never changed.
 */

#include <vector>
#include <cmath>
#include <limits>
#include <algorithm>
#include <functional>
#include "fhgisutil.h"
#include "fhimagefilters.h"
#include "fhpatchmatch.h"
#include "../algorithms/rasteralgorithms/priorityflood.h"

namespace fhti
{

using fhfilt::Grid;

// floods the cells of the gaps from their edge, lowest first (priorityflood.h): a cell of a gap gets at least the
// height of the cell it was reached from plus eps, so every cell of a gap has a way down to the edge (a known cell, or
// the edge of the map). Pits not deeper than tolerance keep their height. Returns how much every cell was raised.
inline std::vector<float> DrainGaps(Grid & z, const std::vector<char> & gap, double eps, double tolerance)
{
    int W = z.w, H = z.h;
    size_t N = z.N();
    //the start: the known cells next to a gap, and the cells of gaps at the edge of the map (water leaves there)
    std::vector<size_t> start;
    for(int r = 0; r < H; r++) for(int c = 0; c < W; c++)
    {
        size_t i = (size_t)(r) * W + c;
        if(std::isnan(z.v[i])) continue;
        bool edge = r == 0 || c == 0 || r == H - 1 || c == W - 1;
        if(gap[i]) { if(edge) start.push_back(i); continue; }
        for(int k = 0; k < 8; k++)
        {
            int rr = r + pflood::NR[k], cc = c + pflood::NC[k];
            if(rr >= 0 && cc >= 0 && rr < H && cc < W && gap[(size_t)(rr) * W + cc]) { start.push_back(i); break; }
        }
    }
    std::vector<float> filled(z.v);
    pflood::Flood(filled,H,W,start,[&](size_t j){ return gap[j] != 0; },eps,true);
    std::vector<float> raised(N,0.0f);
    for(size_t i = 0; i < N; i++)
    {
        if(!gap[i] || std::isnan(z.v[i])) continue;
        float d = filled[i] - z.v[i];
        if(d > tolerance)
        {
            raised[i] = d;
            z.v[i] = filled[i];
        }
    }
    return raised;
}

// the whole map flooded from its edges and missing cells (for the directions of the flow only)
inline Grid FilledForFlow(const Grid & z, double eps)
{
    Grid f = z;
    pflood::FillFromEdges(f.v,z.h,z.w,eps);
    return f;
}

// the steepest way down of every cell (-1: none) and the number of cells that flow through it
inline void FlowD8(const Grid & f, std::vector<int> & down, std::vector<float> & acc)
{
    int W = f.w, H = f.h;
    size_t N = f.N();
    down.assign(N,-1);
    acc.assign(N,1.0f);
    for(int r = 0; r < H; r++) for(int c = 0; c < W; c++)
    {
        size_t i = (size_t)(r) * W + c;
        if(std::isnan(f.v[i])) { acc[i] = 0.0f; continue; }
        double best = 0.0;
        for(int k = 0; k < 8; k++)
        {
            int rr = r + pflood::NR[k], cc = c + pflood::NC[k];
            if(rr < 0 || cc < 0 || rr >= H || cc >= W) continue;
            size_t j = (size_t)(rr) * W + cc;
            if(std::isnan(f.v[j])) continue;
            double s = (f.v[i] - f.v[j]) / ((pflood::NR[k] != 0 && pflood::NC[k] != 0)? 1.41421356 : 1.0);
            if(s > best) { best = s; down[i] = (int)(j); }
        }
    }
    //(highest first: every cell passes its count on)
    std::vector<size_t> order;
    order.reserve(N);
    for(size_t i = 0; i < N; i++) if(!std::isnan(f.v[i])) order.push_back(i);
    std::sort(order.begin(),order.end(),[&](size_t a, size_t b){ return f.v[a] > f.v[b]; });
    for(size_t i : order) if(down[i] >= 0) acc[(size_t)(down[i])] += acc[i];
}

struct Settings
{
    int patch = 7;
    int iterations = 5;
    int levels = 4;
    unsigned seed = 1;
    double texture = 1.0;           // how much of the texture of the terrain (0: only the drained smooth surface)
    int smooth = 0;                 // the radius of the smooth form (cells; 0: twice the patch)
    bool channels = true;
    double channel_cells = 0.0;     // channels: the cells that flow through a cell (0: 1 % of the known cells, at least 50)
    int channel_width = 1;          // cells on each side of the bed that are lowered with it
    double eps = 1e-4;              // the least fall from cell to cell in a gap (units of the heights)
    double tolerance = 0.0;         // pits in a gap not deeper than this stay
};

struct Result
{
    size_t filled = 0, raised = 0, channels = 0, carved = 0;
    std::vector<float> raise;       // how much every cell was raised to drain
    std::vector<char> channel;      // the cells of the carved channels
};

inline bool Fill(Grid & z, const std::vector<char> & gap, const Settings & s, Result & res, std::string & err)
{
    int W = z.w, H = z.h;
    size_t N = z.N();
    size_t ngap = 0, nknown = 0;
    for(size_t i = 0; i < N; i++)
    {
        if(gap[i]) ngap++;
        else if(!std::isnan(z.v[i])) nknown++;
    }
    if(ngap == 0) return true;
    if(nknown < 9) { err = "Too few known cells to fill from"; return false; }
    Grid known = z;
    for(size_t i = 0; i < N; i++) if(gap[i]) known.v[i] = fhfilt::NaNf;
    //1. the reference: the slopes continued into the gaps (biharmonic, coarse to fine), then drained
    Grid ref = fhfilt::SweepFill(known,1e30,0.0);
    for(size_t i = 0; i < N; i++) if(std::isnan(ref.v[i])) ref.v[i] = 0.0f;
    fhfilt::FillLevels(ref,gap,2,40);
    for(size_t i = 0; i < N; i++) if(!gap[i]) ref.v[i] = known.v[i];
    if(!fhgis::Tick(0.15)) { err = "Cancelled"; return false; }
    DrainGaps(ref,gap,s.eps,0.0);
    //2. the texture: the terrain minus its smooth form, filled into the gaps from the rest of the map
    Grid cand = ref;
    if(s.texture > 0.0)
    {
        int rad = s.smooth > 0? s.smooth : std::max(3,2 * s.patch);
        Grid sm = fhfilt::BoxMean(known,rad,rad);
        fhpm::Image t;
        t.w = W; t.h = H;
        t.v.assign(N,NAN);
        std::vector<float> rv;
        for(size_t i = 0; i < N; i++)
        {
            if(gap[i] || std::isnan(known.v[i]) || std::isnan(sm.v[i])) continue;
            t.v[i] = known.v[i] - sm.v[i];
            rv.push_back(t.v[i]);
        }
        if(rv.size() > 9)
        {
            std::sort(rv.begin(),rv.end());
            float lo = rv[rv.size() / 100], hi = rv[rv.size() - 1 - rv.size() / 100];
            std::vector<char> hole(N,0);
            for(size_t i = 0; i < N; i++) hole[i] = gap[i] || std::isnan(t.v[i]);
            if(!fhpm::Inpaint(t,hole,std::max(1,s.patch / 2),s.iterations,s.levels,s.seed,err)) return false;
            for(size_t i = 0; i < N; i++)
            {
                if(!gap[i] || !std::isfinite(t.v[i])) continue;
                cand.v[i] = (float)(ref.v[i] + s.texture * std::clamp(t.v[i],lo,hi));
            }
        }
    }
    if(!fhgis::Tick(0.7)) { err = "Cancelled"; return false; }
    //3. the channels into the gaps, carried on through them
    res.channel.assign(N,0);
    if(s.channels)
    {
        //(on the smooth reference, without the texture: the paths follow the valleys and do not wander; a larger least
        //fall here, so the flats of the drained gaps have clear directions)
        Grid flow = FilledForFlow(ref,std::max(s.eps,1e-3));
        std::vector<int> down;
        std::vector<float> acc;
        FlowD8(flow,down,acc);
        double thr = s.channel_cells > 0.0? s.channel_cells : std::max(50.0,0.01 * (double)(nknown));
        //(the gaps numbered, and the known channel cells where water leaves each gap)
        std::vector<int> label(N,-1);
        int nlab = 0;
        for(size_t i = 0; i < N; i++)
        {
            if(!gap[i] || label[i] >= 0) continue;
            std::vector<size_t> st(1,i);
            label[i] = nlab;
            while(!st.empty())
            {
                size_t q = st.back();
                st.pop_back();
                int qr = (int)(q / (size_t)(W)), qc = (int)(q % (size_t)(W));
                for(int d = 0; d < 8; d++)
                {
                    int rr = qr + pflood::NR[d], cc = qc + pflood::NC[d];
                    if(rr < 0 || cc < 0 || rr >= H || cc >= W) continue;
                    size_t j = (size_t)(rr) * W + cc;
                    if(gap[j] && label[j] < 0) { label[j] = nlab; st.push_back(j); }
                }
            }
            nlab++;
        }
        std::vector<std::vector<size_t>> outs(nlab);
        for(size_t i = 0; i < N; i++)
        {
            if(gap[i] || std::isnan(known.v[i]) || acc[i] < thr || (down[i] >= 0 && gap[(size_t)(down[i])])) continue;
            int r = (int)(i / (size_t)(W)), c = (int)(i % (size_t)(W));
            int lab = -1;
            for(int d = 0; d < 8 && lab < 0; d++)
            {
                int rr = r + pflood::NR[d], cc = c + pflood::NC[d];
                if(rr < 0 || cc < 0 || rr >= H || cc >= W) continue;
                size_t j = (size_t)(rr) * W + cc;
                //(next to the gap and not flowing into it: the channel comes out of the gap here)
                if(gap[j]) lab = label[j];
            }
            if(lab >= 0) outs[(size_t)(lab)].push_back(i);
        }
        struct Chan { size_t k, exit; std::vector<size_t> path; };
        std::vector<Chan> found;
        for(size_t k = 0; k < N; k++)
        {
            //(a known channel cell that flows into a gap)
            if(gap[k] || std::isnan(known.v[k]) || acc[k] < thr || down[k] < 0 || !gap[(size_t)(down[k])]) continue;
            std::vector<size_t> path;
            size_t cur = (size_t)(down[k]);
            size_t exit = N;
            while(path.size() < N)
            {
                path.push_back(cur);
                int nx = down[cur];
                if(nx < 0) break;
                if(!gap[(size_t)(nx)]) { exit = (size_t)(nx); break; }
                cur = (size_t)(nx);
            }
            if(path.empty()) continue;
            //where the channel leaves: where the flow comes out, if a channel leaves there, else the nearest lower
            //channel that leaves the same gap; the path then straight from the entry to it, if it stays in the gap
            //(the flow inside a gap can wander along its rim)
            {
                const std::vector<size_t> & ol = outs[(size_t)(label[path[0]])];
                bool atchan = exit < N && std::find(ol.begin(),ol.end(),exit) != ol.end();
                if(!atchan)
                {
                    double best = 1e300;
                    size_t pick = N;
                    int er = (int)(path[0] / (size_t)(W)), ec = (int)(path[0] % (size_t)(W));
                    for(size_t o : ol)
                    {
                        if(!(known.v[o] < known.v[k])) continue;
                        double dr = (double)((int)(o / (size_t)(W)) - er), dc = (double)((int)(o % (size_t)(W)) - ec);
                        double d2 = dr * dr + dc * dc;
                        if(d2 < best) { best = d2; pick = o; }
                    }
                    if(pick < N) exit = pick;
                }
                if(exit < N)
                {
                    int r0 = (int)(path[0] / (size_t)(W)), c0 = (int)(path[0] % (size_t)(W));
                    int r1 = (int)(exit / (size_t)(W)), c1 = (int)(exit % (size_t)(W));
                    int n = std::max(std::abs(r1 - r0),std::abs(c1 - c0));
                    std::vector<size_t> line;
                    bool inside = true;
                    for(int t = 0; t < n && inside; t++)
                    {
                        double f = n > 0? (double)(t) / (double)(n) : 0.0;
                        size_t j = (size_t)(std::lround(r0 + f * (r1 - r0))) * W + (size_t)(std::lround(c0 + f * (c1 - c0)));
                        if(!gap[j]) { inside = (t > 0 && j == exit); break; }
                        if(line.empty() || line.back() != j) line.push_back(j);
                    }
                    if(inside && !line.empty()) path = line;
                    else if(!atchan && !path.empty())
                    {
                        //(no straight way: the flow path, leaving where it leaves)
                        exit = N;
                        int nx = down[path.back()];
                        if(nx >= 0 && !gap[(size_t)(nx)]) exit = (size_t)(nx);
                    }
                }
            }
            found.push_back({k,exit,path});
        }
        //one channel per river: the entries next to a larger one that leaves where it leaves are the same river (a wide
        //river, or flow lines along the edge of the gap), so only the largest is kept
        std::sort(found.begin(),found.end(),[&](const Chan & a, const Chan & b) { return acc[a.k] > acc[b.k]; });
        std::vector<Chan> kept;
        int reach = 3 + 2 * s.channel_width;
        for(const Chan & f : found)
        {
            bool same = false;
            int fr = (int)(f.k / (size_t)(W)), fc = (int)(f.k % (size_t)(W));
            for(const Chan & g : kept)
            {
                int gr = (int)(g.k / (size_t)(W)), gc = (int)(g.k % (size_t)(W));
                bool close = std::abs(fr - gr) <= reach && std::abs(fc - gc) <= reach;
                if(f.exit < N && f.exit == g.exit) same = true;
                else if(close && label[f.path[0]] == label[g.path[0]]) same = true;
                if(same) break;
            }
            if(!same) kept.push_back(f);
        }
        for(const Chan & ch : kept)
        {
            size_t k = ch.k, exit = ch.exit;
            const std::vector<size_t> & path = ch.path;
            res.channels++;
            //the bed: from the height where it enters down to where it leaves, falling evenly
            double z0 = known.v[k];
            double z1 = exit < N && !std::isnan(known.v[exit])? (double)(known.v[exit]) : (double)(cand.v[path.back()]);
            z1 = std::min(z1,z0 - s.eps * (double)(path.size()));
            //(the depth of the channel where it enters: below its neighbours, for the banks)
            double nb = 0;
            int nn = 0;
            int kr = (int)(k / (size_t)(W)), kc = (int)(k % (size_t)(W));
            for(int d = 0; d < 8; d++)
            {
                int rr = kr + pflood::NR[d], cc = kc + pflood::NC[d];
                if(rr < 0 || cc < 0 || rr >= H || cc >= W) continue;
                float v = known.v[(size_t)(rr) * W + cc];
                if(!std::isnan(v)) { nb += v; nn++; }
            }
            double depth = nn > 0? std::max(0.0,nb / nn - z0) : 0.0;
            for(size_t p = 0; p < path.size(); p++)
            {
                double f = (double)(p + 1) / (double)(path.size() + 1);
                double bed = z0 + (z1 - z0) * f;
                size_t i = path[p];
                if(cand.v[i] > bed) { cand.v[i] = (float)(bed); res.carved++; }
                res.channel[i] = 1;
                //(the banks: a few cells on each side, rising from the bed)
                int pr = (int)(i / (size_t)(W)), pc = (int)(i % (size_t)(W));
                for(int dr = -s.channel_width; dr <= s.channel_width; dr++) for(int dc = -s.channel_width; dc <= s.channel_width; dc++)
                {
                    int rr = pr + dr, cc = pc + dc;
                    if((dr == 0 && dc == 0) || rr < 0 || cc < 0 || rr >= H || cc >= W) continue;
                    size_t j = (size_t)(rr) * W + cc;
                    if(!gap[j]) continue;
                    double dist = std::sqrt((double)(dr * dr + dc * dc)) / (double)(s.channel_width + 1);
                    double bank = bed + depth * std::min(1.0,dist);
                    if(cand.v[j] > bank) cand.v[j] = (float)(bank);
                }
            }
        }
    }
    if(!fhgis::Tick(0.85)) { err = "Cancelled"; return false; }
    //4. no new depressions: the gaps drained once more (pits deeper than the tolerance raised to where they spill)
    res.raise = DrainGaps(cand,gap,s.eps,s.tolerance);
    for(size_t i = 0; i < N; i++)
    {
        if(!gap[i]) { cand.v[i] = known.v[i]; continue; }
        if(std::isfinite(cand.v[i])) res.filled++;
        if(res.raise[i] > 0.0f) res.raised++;
    }
    z = cand;
    return true;
}

} // namespace fhti

// (defined in fhterraininpaint.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterTerrainInpaintTools();

#endif // FHTERRAININPAINT_H
