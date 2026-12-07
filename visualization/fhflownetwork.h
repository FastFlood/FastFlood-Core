#ifndef FHFLOWNETWORK_H
#define FHFLOWNETWORK_H

/*
 * A flow network of a grid that is built once and used for many operations, with one or several flow directions per
 * cell:
 *  - from a drain direction map (Ldd, 1..9 as the keypad, 5 a pit)
 *  - from the 4 flow fraction maps of FastFlood (LddInf / GetDInfiniteNetwork: left, right, up, down)
 *  - from an elevation model: d8 or mfd (Freeman/Quinn over 8 neighbours) over the elevation filled by a priority
 *    flood (water finds its way through depressions, as the A* search of r.watershed), or inf (the 4 fraction network
 *    of FastFlood)
 * The cells are sorted in levels (the longest path from a source): a cell depends only on cells of lower levels, so
 * every level is processed in parallel (the design of ECMWF earthkit-hydro). Every cell sums its own inflows, so the
 * results are the same on any number of cores.
 * Operations: accumulation (sum, maximum, minimum, average), the share of every cell that reaches outlets
 * (catchments for several flow directions), distances and heights along the flow to targets (streams, outlets), the
 * longest flow path upstream, and the dominant direction (a tree) for stream segments and orders.
 */

#include <queue>
#include "fhgisutil.h"
#include "../algorithms/rasteralgorithms/hydrology.h"
#include "../algorithms/rasteralgorithms/spread.h"
#include "../algorithms/rasteralgorithms/spreadflow.h"
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/dinfinite.h"
#include "../algorithms/rasteralgorithms/priorityflood.h"

namespace fhflow
{

struct Network
{
    int R = 0, C = 0;
    std::vector<char> valid;
    // the out edges of every cell (compressed rows): to, fraction, length (m)
    std::vector<int> ostart, oto;
    std::vector<float> ofrac, olen;
    // the in edges
    std::vector<int> istart, ifrom;
    std::vector<float> ifrac, ilen;
    // the cells by level (upstream first), and the level of every cell (-1: not in the network, loops)
    std::vector<int> order, levelstart, level;
    std::vector<int> parent;     //(the dominant out edge: the largest fraction; -1 none)
    int loops = 0;
    double dx = 1, dy = 1;
    size_t N() const { return (size_t)(R) * C; }
    int Index(int r, int c) const { return r * C + c; }
};

inline void Finish(Network & n, const std::vector<std::vector<std::pair<int,float>>> & out)
{
    size_t N = n.N();
    n.ostart.assign(N + 1,0);
    for(size_t i = 0; i < N; i++) n.ostart[i + 1] = n.ostart[i] + (int)(out[i].size());
    n.oto.resize((size_t)(n.ostart[N]));
    n.ofrac.resize(n.oto.size());
    n.olen.resize(n.oto.size());
    std::vector<int> indeg(N,0);
    for(size_t i = 0; i < N; i++)
    {
        int k = n.ostart[i];
        for(auto & e : out[i])
        {
            n.oto[(size_t)(k)] = e.first;
            n.ofrac[(size_t)(k)] = e.second;
            int r0 = (int)(i) / n.C, c0 = (int)(i) % n.C, r1 = e.first / n.C, c1 = e.first % n.C;
            n.olen[(size_t)(k)] = (float)(std::hypot((r1 - r0) * n.dy,(c1 - c0) * n.dx));
            indeg[(size_t)(e.first)]++;
            k++;
        }
    }
    n.istart.assign(N + 1,0);
    for(size_t i = 0; i < N; i++) n.istart[i + 1] = n.istart[i] + indeg[i];
    n.ifrom.resize((size_t)(n.istart[N]));
    n.ifrac.resize(n.ifrom.size());
    n.ilen.resize(n.ifrom.size());
    std::vector<int> fill(n.istart.begin(),n.istart.end() - 1);
    for(size_t i = 0; i < N; i++) for(int k = n.ostart[i]; k < n.ostart[i + 1]; k++)
    {
        int j = n.oto[(size_t)(k)];
        int p = fill[(size_t)(j)]++;
        n.ifrom[(size_t)(p)] = (int)(i);
        n.ifrac[(size_t)(p)] = n.ofrac[(size_t)(k)];
        n.ilen[(size_t)(p)] = n.olen[(size_t)(k)];
    }
    //levels (Kahn): a cell gets the level after all its upstream cells
    n.level.assign(N,-1);
    std::vector<int> cur, nxt;
    for(size_t i = 0; i < N; i++) if(n.valid[i] && indeg[i] == 0) cur.push_back((int)(i));
    n.order.clear();
    n.levelstart.clear();
    int lv = 0;
    while(!cur.empty())
    {
        n.levelstart.push_back((int)(n.order.size()));
        nxt.clear();
        for(int i : cur)
        {
            n.level[(size_t)(i)] = lv;
            n.order.push_back(i);
            for(int k = n.ostart[(size_t)(i)]; k < n.ostart[(size_t)(i) + 1]; k++)
            {
                int j = n.oto[(size_t)(k)];
                if(--indeg[(size_t)(j)] == 0) nxt.push_back(j);
            }
        }
        std::swap(cur,nxt);
        lv++;
    }
    n.levelstart.push_back((int)(n.order.size()));
    n.loops = 0;
    for(size_t i = 0; i < N; i++) if(n.valid[i] && n.level[i] < 0) n.loops++;
    n.parent.assign(N,-1);
    for(size_t i = 0; i < N; i++)
    {
        float best = 0.0f;
        for(int k = n.ostart[i]; k < n.ostart[i + 1]; k++) if(n.ofrac[(size_t)(k)] > best) { best = n.ofrac[(size_t)(k)]; n.parent[i] = n.oto[(size_t)(k)]; }
    }
}

inline void Init(Network & n, const GeoMapf * like)
{
    n.R = like->nrRows();
    n.C = like->nrCols();
    fhgis::CellMeters(like,n.dx,n.dy);
    n.valid.assign(n.N(),0);
}

// from a drain direction map (1..9, 5 a pit)
inline Network FromLdd(const GeoMapf * ldd)
{
    Network n;
    Init(n,ldd);
    const int * dr = fhhydro::LddDR();
    const int * dc = fhhydro::LddDC();
    std::vector<std::vector<std::pair<int,float>>> out(n.N());
    for(int r = 0; r < n.R; r++) for(int c = 0; c < n.C; c++)
    {
        float v = ldd->data[r][c];
        if(fhgis::IsMV(v)) continue;
        n.valid[(size_t)(n.Index(r,c))] = 1;
    }
    for(int r = 0; r < n.R; r++) for(int c = 0; c < n.C; c++)
    {
        float v = ldd->data[r][c];
        if(fhgis::IsMV(v)) continue;
        int d = (int)(std::lround(v));
        if(d < 1 || d > 9 || d == 5) continue;
        int rr = r + dr[d], cc = c + dc[d];
        if(rr < 0 || cc < 0 || rr >= n.R || cc >= n.C || !n.valid[(size_t)(n.Index(rr,cc))]) continue;
        out[(size_t)(n.Index(r,c))].push_back({n.Index(rr,cc),1.0f});
    }
    Finish(n,out);
    return n;
}

// from the 4 flow fractions of FastFlood (left: to the column before, right, up: to the row before, down); the signs
// of the maps do not matter (left and up are negative in FastFlood)
inline Network FromFractions(const GeoMapf * left, const GeoMapf * right, const GeoMapf * up, const GeoMapf * down)
{
    Network n;
    Init(n,left);
    std::vector<std::vector<std::pair<int,float>>> out(n.N());
    auto val = [](const GeoMapf * m, int r, int c) { float v = m->data[r][c]; return fhgis::IsMV(v)? 0.0f : std::fabs(v); };
    for(int r = 0; r < n.R; r++) for(int c = 0; c < n.C; c++)
        n.valid[(size_t)(n.Index(r,c))] = !(fhgis::IsMV(left->data[r][c]) && fhgis::IsMV(right->data[r][c]) && fhgis::IsMV(up->data[r][c]) && fhgis::IsMV(down->data[r][c]));
    for(int r = 0; r < n.R; r++) for(int c = 0; c < n.C; c++)
    {
        if(!n.valid[(size_t)(n.Index(r,c))]) continue;
        auto add = [&](int rr, int cc, float f)
        {
            if(f <= 1e-10f || rr < 0 || cc < 0 || rr >= n.R || cc >= n.C || !n.valid[(size_t)(n.Index(rr,cc))]) return;
            out[(size_t)(n.Index(r,c))].push_back({n.Index(rr,cc),f});
        };
        add(r,c - 1,val(left,r,c));
        add(r,c + 1,val(right,r,c));
        add(r - 1,c,val(up,r,c));
        add(r + 1,c,val(down,r,c));
    }
    Finish(n,out);
    return n;
}

// the elevation filled by a priority flood from the edges and missing values (Barnes et al. 2014); order: the cells
// in the order they were reached (from the outlets up), from: the cell they were reached from (-1: an outlet)
inline void PriorityFlood(const GeoMapf * dem, std::vector<float> & filled, std::vector<int> & from, std::vector<int> & order)
{
    int R = dem->nrRows(), C = dem->nrCols();
    filled.resize((size_t)(R) * C);
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        float z = dem->data[r][c];
        filled[(size_t)(r) * C + c] = fhgis::IsMV(z)? NAN : z;
    }
    pflood::FillFromEdges(filled,R,C,0.0,&from,&order);
    //(missing cells 0, as before)
    for(float & v : filled) if(std::isnan(v)) v = 0.0f;
}

// from an elevation model: d8, mfd (convergence: the exponent of the slope of Freeman 1991; 1.1) or inf
inline Network FromDem(const GeoMapf * dem, const std::string & method, double convergence = 1.1, std::vector<float> * filled_out = nullptr)
{
    if(method == "inf")
    {
        std::vector<GeoMapf *> f = GetDInfiniteNetwork(const_cast<GeoMapf *>(dem),0.0f,0);
        Network n = FromFractions(f[0],f[1],f[2],f[3]);
        for(GeoMapf * m : f) delete m;
        return n;
    }
    Network n;
    Init(n,dem);
    std::vector<float> filled;
    std::vector<int> from, order;
    PriorityFlood(dem,filled,from,order);
    std::vector<int> rank(n.N(),-1);
    for(size_t k = 0; k < order.size(); k++) rank[(size_t)(order[k])] = (int)(k);
    for(int i : order) n.valid[(size_t)(i)] = 1;
    static const int DR[8] = {-1,-1,0,1,1,1,0,-1}, DC[8] = {0,1,1,1,0,-1,-1,-1};
    std::vector<std::vector<std::pair<int,float>>> out(n.N());
    bool mfd = method == "mfd";
    for(int i : order)
    {
        int r = i / n.C, c = i % n.C;
        float zi = filled[(size_t)(i)];
        //(steepest descent on the filled surface; on flats the cell it was reached from, which leads to the outlet)
        double best = 0.0;
        int bj = -1;
        std::vector<std::pair<int,double>> lower;
        for(int k = 0; k < 8; k++)
        {
            int rr = r + DR[k], cc = c + DC[k];
            if(rr < 0 || cc < 0 || rr >= n.R || cc >= n.C) continue;
            int j = rr * n.C + cc;
            if(rank[(size_t)(j)] < 0) continue;
            double drop = zi - filled[(size_t)(j)];
            if(drop <= 0.0) continue;
            double L = std::hypot(DR[k] * n.dy,DC[k] * n.dx);
            double s = drop / L;
            if(s > best) { best = s; bj = j; }
            //(the length of the contour: half a cell to the sides, 0.354 diagonal, Quinn et al. 1991)
            double w = (DR[k] == 0 || DC[k] == 0)? 0.5 : 0.354;
            lower.push_back({j,std::pow(s,convergence) * w});
        }
        if(bj < 0)
        {
            if(from[(size_t)(i)] >= 0) out[(size_t)(i)].push_back({from[(size_t)(i)],1.0f});
            continue;
        }
        if(!mfd) { out[(size_t)(i)].push_back({bj,1.0f}); continue; }
        double sum = 0;
        for(auto & l : lower) sum += l.second;
        for(auto & l : lower) out[(size_t)(i)].push_back({l.first,(float)(l.second / sum)});
    }
    Finish(n,out);
    if(filled_out) *filled_out = filled;
    return n;
}

// --- operations --------------------------------------------------------------------------------------------------------

// runs f(i) for the cells of every level, upstream first (forward) or downstream first; levels with many cells in
// parallel
inline void ByLevels(const Network & n, bool forward, const std::function<void(int)> & f)
{
    int L = (int)(n.levelstart.size()) - 1;
    for(int a = 0; a < L; a++)
    {
        int l = forward? a : L - 1 - a;
        int s = n.levelstart[(size_t)(l)], e = n.levelstart[(size_t)(l) + 1];
        if(e - s < 4096)
        {
            for(int k = s; k < e; k++) f(n.order[(size_t)(k)]);
        }
        else
        {
            unsigned th = std::max(1u,std::thread::hardware_concurrency());
            std::vector<std::thread> pool;
            int chunk = (e - s + (int)(th) - 1) / (int)(th);
            for(unsigned t = 0; t < th; t++)
            {
                int a0 = s + (int)(t) * chunk, a1 = std::min(e,a0 + chunk);
                if(a0 >= a1) break;
                pool.emplace_back([&,a0,a1]() { for(int k = a0; k < a1; k++) f(n.order[(size_t)(k)]); });
            }
            for(auto & t : pool) t.join();
        }
    }
}

// accumulation of a material (empty: 1 per cell): sum, max, min or average (the average of the upstream cells
// weighted by their share)
inline std::vector<double> Accumulate(const Network & n, const std::vector<double> & material, const std::string & op)
{
    size_t N = n.N();
    std::vector<double> acc(N,std::nan("")), area(N,0.0);
    bool sum = op == "sum" || op == "average", mx = op == "max" || op == "maximum", mn = op == "min" || op == "minimum";
    ByLevels(n,true,[&](int i)
    {
        double m = material.empty()? 1.0 : material[(size_t)(i)];
        bool hasm = std::isfinite(m);
        double v = hasm? m : (sum? 0.0 : std::nan(""));
        double a = hasm? 1.0 : 0.0;
        for(int k = n.istart[(size_t)(i)]; k < n.istart[(size_t)(i) + 1]; k++)
        {
            int u = n.ifrom[(size_t)(k)];
            double au = acc[(size_t)(u)];
            if(!std::isfinite(au)) continue;
            double f = n.ifrac[(size_t)(k)];
            if(sum) { v += f * au; a += f * area[(size_t)(u)]; }
            else if(mx) v = std::isfinite(v)? std::max(v,au) : au;
            else if(mn) v = std::isfinite(v)? std::min(v,au) : au;
        }
        acc[(size_t)(i)] = v;
        area[(size_t)(i)] = a;
    });
    if(op == "average") for(size_t i = 0; i < N; i++) acc[i] = area[i] > 0? acc[i] / area[i] : std::nan("");
    return acc;
}

// the share of the water of every cell that reaches the targets (target[i] true: share 1), and the target it
// mostly reaches (the label of the target, through the dominant direction)
inline void Shares(const Network & n, const std::vector<int> & target, std::vector<double> & share, std::vector<int> & label)
{
    size_t N = n.N();
    share.assign(N,0.0);
    label.assign(N,0);
    ByLevels(n,false,[&](int i)
    {
        if(target[(size_t)(i)] > 0) { share[(size_t)(i)] = 1.0; label[(size_t)(i)] = target[(size_t)(i)]; return; }
        double s = 0;
        for(int k = n.ostart[(size_t)(i)]; k < n.ostart[(size_t)(i) + 1]; k++) s += n.ofrac[(size_t)(k)] * share[(size_t)(n.oto[(size_t)(k)])];
        share[(size_t)(i)] = s;
        //(the label of the out edge that carries the most to targets)
        double best = 0;
        for(int k = n.ostart[(size_t)(i)]; k < n.ostart[(size_t)(i) + 1]; k++)
        {
            int j = n.oto[(size_t)(k)];
            double w = n.ofrac[(size_t)(k)] * share[(size_t)(j)];
            if(w > best && label[(size_t)(j)] > 0) { best = w; label[(size_t)(i)] = label[(size_t)(j)]; }
        }
    });
}

// along the flow down to targets: the expected distance (m) and the expected value of the targets reached (for
// example their elevation: the height above them); cells that reach no target get nan
inline void Downstream(const Network & n, const std::vector<char> & target, const std::vector<double> & tvalue, std::vector<double> & dist, std::vector<double> & value)
{
    size_t N = n.N();
    dist.assign(N,std::nan(""));
    value.assign(N,std::nan(""));
    ByLevels(n,false,[&](int i)
    {
        if(target[(size_t)(i)]) { dist[(size_t)(i)] = 0.0; value[(size_t)(i)] = tvalue.empty()? 0.0 : tvalue[(size_t)(i)]; return; }
        double fs = 0, d = 0, v = 0;
        for(int k = n.ostart[(size_t)(i)]; k < n.ostart[(size_t)(i) + 1]; k++)
        {
            int j = n.oto[(size_t)(k)];
            if(!std::isfinite(dist[(size_t)(j)])) continue;
            double f = n.ofrac[(size_t)(k)];
            fs += f; d += f * (dist[(size_t)(j)] + n.olen[(size_t)(k)]); v += f * value[(size_t)(j)];
        }
        if(fs > 0) { dist[(size_t)(i)] = d / fs; value[(size_t)(i)] = v / fs; }
    });
}

// the longest flow path upstream of every cell (m), over the edges with at least min_frac of the flow
inline std::vector<double> LongestUpstream(const Network & n, double min_frac = 0.0)
{
    std::vector<double> up(n.N(),0.0);
    ByLevels(n,true,[&](int i)
    {
        double m = 0;
        for(int k = n.istart[(size_t)(i)]; k < n.istart[(size_t)(i) + 1]; k++)
            if(n.ifrac[(size_t)(k)] > min_frac) m = std::max(m,up[(size_t)(n.ifrom[(size_t)(k)])] + n.ilen[(size_t)(k)]);
        up[(size_t)(i)] = m;
    });
    return up;
}

// --- maps --------------------------------------------------------------------------------------------------------------

inline std::vector<double> Values(const GeoMapf * m)
{
    std::vector<double> v((size_t)(m->nrRows()) * m->nrCols());
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) { float x = m->data[r][c]; v[(size_t)(r) * m->nrCols() + c] = fhgis::IsMV(x)? std::nan("") : x; }
    return v;
}
inline GeoMapf * ToMap(const Network & n, const GeoMapf * like, const std::vector<double> & v)
{
    GeoMapf * m = fhgis::NewMV(like);
    for(int r = 0; r < n.R; r++) for(int c = 0; c < n.C; c++)
    {
        size_t i = (size_t)(n.Index(r,c));
        if(n.valid[i] && std::isfinite(v[i])) m->data[r][c] = (float)(v[i]);
    }
    return m;
}
inline GeoMapf * ToMapI(const Network & n, const GeoMapf * like, const std::vector<int> & v, int none = 0)
{
    GeoMapf * m = fhgis::NewMV(like);
    for(int r = 0; r < n.R; r++) for(int c = 0; c < n.C; c++)
    {
        size_t i = (size_t)(n.Index(r,c));
        if(n.valid[i] && v[i] != none) m->data[r][c] = (float)(v[i]);
    }
    return m;
}

// the dominant direction as a drain direction map (1..9, 5 at outlets and pits)
inline GeoMapf * LddOf(const Network & n, const GeoMapf * like)
{
    GeoMapf * m = fhgis::NewMV(like);
    for(int r = 0; r < n.R; r++) for(int c = 0; c < n.C; c++)
    {
        size_t i = (size_t)(n.Index(r,c));
        if(!n.valid[i]) continue;
        int p = n.parent[i];
        if(p < 0) { m->data[r][c] = 5.0f; continue; }
        int dr = p / n.C - r, dc = p % n.C - c;
        //(keypad: 7 8 9 / 4 5 6 / 1 2 3)
        int d = dr == -1? (dc == -1? 7 : (dc == 0? 8 : 9)) : (dr == 0? (dc == -1? 4 : 6) : (dc == -1? 1 : (dc == 0? 2 : 3)));
        m->data[r][c] = (float)(d);
    }
    return m;
}

// --- the network of a tool ---------------------------------------------------------------------------------------------

// the parameters: a drain direction map (ldd), the 4 fractions (frac_left, frac_right, frac_up, frac_down) or an
// elevation model (dem) with a method
inline std::vector<ToolParam> NetworkParams(bool dem_required = false)
{
    return {ParamData("dem","The elevation model (for the network when there is no ldd or fractions)","Map",!dem_required),
            ParamChoice("method","Flow directions from the elevation: d8 (one), mfd (all lower neighbours), inf (the 4 fraction network of FastFlood)",{"d8","mfd","inf"},"d8"),
            ParamNumber("convergence","Exponent of the slope for mfd (higher: more convergent)",1.1,0.1,100.0),
            ParamData("ldd","A drain direction map (instead of the elevation)","Map",true),
            ParamData("frac_left","Flow fractions to the left (from LddInf; instead of the elevation)","Map",true),
            ParamData("frac_right","Flow fractions to the right","Map",true),
            ParamData("frac_up","Flow fractions up","Map",true),
            ParamData("frac_down","Flow fractions down","Map",true)};
}
inline bool NetworkOf(ToolContext & ctx, Network & n, const GeoMapf *& like)
{
    GeoMapf * ldd = ctx.args.GetData<GeoMapf>("ldd");
    GeoMapf * fl = ctx.args.GetData<GeoMapf>("frac_left");
    GeoMapf * fr = ctx.args.GetData<GeoMapf>("frac_right");
    GeoMapf * fu = ctx.args.GetData<GeoMapf>("frac_up");
    GeoMapf * fd = ctx.args.GetData<GeoMapf>("frac_down");
    GeoMapf * dem = ctx.args.GetData<GeoMapf>("dem");
    if(fl || fr || fu || fd)
    {
        if(!(fl && fr && fu && fd)) { ctx.error = "Give all 4 flow fractions (frac_left, frac_right, frac_up, frac_down)"; return false; }
        if(!fhgis::SameGrid(fl,fr) || !fhgis::SameGrid(fl,fu) || !fhgis::SameGrid(fl,fd)) { ctx.error = "The flow fractions need the same rows and columns"; return false; }
        n = FromFractions(fl,fr,fu,fd);
        like = fl;
    }
    else if(ldd)
    {
        n = FromLdd(ldd);
        like = ldd;
    }
    else if(dem)
    {
        n = FromDem(dem,ctx.args.GetText("method","d8"),ctx.args.GetNumber("convergence",1.1));
        like = dem;
    }
    else { ctx.error = "Give an elevation model, a drain direction map or the 4 flow fractions"; return false; }
    if(n.loops > 0) ctx.Log("Warning: " + std::to_string(n.loops) + " cells flow in a loop; they are left out");
    return true;
}

} // namespace fhflow

#endif // FHFLOWNETWORK_H
