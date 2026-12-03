#ifndef FHALG_GROUNDWATER_H
#define FHALG_GROUNDWATER_H

/*
 * Groundwater flow in three dimensions (in the spirit of r3.gwflow, written anew): a finite volume model of the
 * confined flow equation  Ss dh/dt = div(K grad h) + q  on layers of cells below a grid.
 *  - cells: rows x columns x layers, every layer with its thickness; hydraulic conductivity per cell horizontally and
 *    vertically (m/day), specific storage (1/m)
 *  - the conductance between two cells: the harmonic mean of their conductivities over the distance between their
 *    centres, times the area of their shared face
 *  - sources: recharge on the top layer (m/day), wells in any cell (m3/day, negative: pumping)
 *  - fixed heads (rivers, lakes, the sea, boundaries) where a head is given; no flow over the other edges
 *  - time: implicit (backward Euler) steps, or the steady state; every step a symmetric positive definite system
 *    solved by conjugate gradients with an incomplete Cholesky preconditioner
 *  - seepage: where the water of the top layer would rise above the top (the terrain), it flows out (springs,
 *    streams, wet valleys): such cells are held at the top as long as water leaves the aquifer through them
 *  - results: the head of every cell, the Darcy velocity, and the water balance (recharge, wells, storage, the flow
 *    in and out at fixed heads and seepage faces)
 */

#include <vector>
#include <cmath>
#include <algorithm>
#include <numeric>

namespace fhalg
{

struct Aquifer
{
    int rows = 0, cols = 0, layers = 1;
    double dx = 1.0, dy = 1.0;
    std::vector<double> dz;                       // the thickness of every layer (m), top first
    std::vector<double> kh, kv, ss;               // per cell (layer major: (l * rows + r) * cols + c); NaN: no aquifer
    std::vector<double> head0;                    // initial heads
    std::vector<double> fixed;                    // fixed head (NaN: free)
    std::vector<double> source;                   // m3/day of every cell (recharge times area, wells)
    std::vector<double> drain;                    // seepage: the level of a drain (NaN: none), and its conductance
    std::vector<double> drain_cond;               //   (m2/day), on when the head is above the level
    std::vector<char> drain_on;
    size_t N() const { return (size_t)(rows) * cols * layers; }
    size_t Id(int l, int r, int c) const { return ((size_t)(l) * rows + r) * cols + c; }
    bool Active(size_t i) const { return std::isfinite(kh[i]) && kh[i] > 0; }
};

struct GroundwaterBalance { double recharge = 0, wells_in = 0, wells_out = 0, fixed_in = 0, fixed_out = 0, seepage = 0, storage = 0; int iterations = 0; double residual = 0; int seepage_rounds = 0; };

struct GroundwaterResult { std::vector<double> head, vx, vy, vz; GroundwaterBalance balance; };

// the conductance (m2/day) between two cells over a face of an area, centres a distance apart, in their own halves
inline double FaceConductance(double k1, double k2, double l1, double l2, double area)
{
    if(!(k1 > 0) || !(k2 > 0)) return 0.0;
    return area / (l1 / k1 + l2 / k2);
}

// time: days of one step (0: the steady state), steps: how many
inline GroundwaterResult GroundwaterFlow(const Aquifer & a, double dt, int steps, int max_iter = 5000, double tol = 1e-8)
{
    size_t N = a.N();
    GroundwaterResult res;
    std::vector<double> h = a.head0;
    for(size_t i = 0; i < N; i++) { if(!std::isfinite(h[i])) h[i] = 0.0; if(std::isfinite(a.fixed[i])) h[i] = a.fixed[i]; }
    //(the 6 conductances of every cell: west, east, north, south, up, down)
    std::vector<double> cw(N,0), ce(N,0), cn(N,0), cs(N,0), cu(N,0), cd(N,0);
    for(int l = 0; l < a.layers; l++) for(int r = 0; r < a.rows; r++) for(int c = 0; c < a.cols; c++)
    {
        size_t i = a.Id(l,r,c);
        if(!a.Active(i)) continue;
        double t = a.dz[(size_t)l];
        if(c + 1 < a.cols) { size_t j = a.Id(l,r,c + 1); double g = a.Active(j)? FaceConductance(a.kh[i],a.kh[j],a.dx / 2,a.dx / 2,a.dy * t) : 0; ce[i] = g; cw[j] = g; }
        if(r + 1 < a.rows) { size_t j = a.Id(l,r + 1,c); double g = a.Active(j)? FaceConductance(a.kh[i],a.kh[j],a.dy / 2,a.dy / 2,a.dx * t) : 0; cs[i] = g; cn[j] = g; }
        if(l + 1 < a.layers) { size_t j = a.Id(l + 1,r,c); double g = a.Active(j)? FaceConductance(a.kv[i],a.kv[j],t / 2,a.dz[(size_t)(l + 1)] / 2,a.dx * a.dy) : 0; cd[i] = g; cu[j] = g; }
    }
    auto nb = [&](size_t i, int k) -> long long
    {
        int c = (int)(i % a.cols), r = (int)((i / a.cols) % a.rows), l = (int)(i / ((size_t)(a.cols) * a.rows));
        switch(k) { case 0: return c > 0? (long long)(a.Id(l,r,c - 1)) : -1; case 1: return c + 1 < a.cols? (long long)(a.Id(l,r,c + 1)) : -1;
                    case 2: return r > 0? (long long)(a.Id(l,r - 1,c)) : -1; case 3: return r + 1 < a.rows? (long long)(a.Id(l,r + 1,c)) : -1;
                    case 4: return l > 0? (long long)(a.Id(l - 1,r,c)) : -1; default: return l + 1 < a.layers? (long long)(a.Id(l + 1,r,c)) : -1; }
    };
    const std::vector<double> * cc[6] = {&cw,&ce,&cn,&cs,&cu,&cd};
    std::vector<char> free_(N,0);
    for(size_t i = 0; i < N; i++) free_[i] = a.Active(i) && !std::isfinite(a.fixed[i]);
    std::vector<double> stor(N,0.0);
    bool steady = dt <= 0;
    for(size_t i = 0; i < N; i++) if(free_[i] && !steady) { int l = (int)(i / ((size_t)(a.cols) * a.rows)); stor[i] = a.ss[i] * a.dx * a.dy * a.dz[(size_t)l] / dt; }
    //(A h = b for the free cells: diagonal, and the product)
    std::vector<double> diag(N,0.0);
    auto drained = [&](size_t i) { return !a.drain_on.empty() && a.drain_on[i] && std::isfinite(a.drain[i]); };
    for(size_t i = 0; i < N; i++) if(free_[i]) { double d = stor[i] + (drained(i)? a.drain_cond[i] : 0.0); for(int k = 0; k < 6; k++) d += (*cc[k])[i]; diag[i] = d > 0? d : 1.0; }
    auto Ax = [&](const std::vector<double> & x, std::vector<double> & y)
    {
        #pragma omp parallel for
        for(long long ii = 0; ii < (long long)(N); ii++)
        {
            size_t i = (size_t)(ii);
            if(!free_[i]) { y[i] = 0; continue; }
            double s = diag[i] * x[i];
            for(int k = 0; k < 6; k++) { long long j = nb(i,k); if(j >= 0 && free_[(size_t)j]) s -= (*cc[k])[i] * x[(size_t)j]; }
            y[i] = s;
        }
    };
    //(the preconditioner: an incomplete Cholesky factorization without fill of the 7 point stencil, cells in the order of
    // their numbers; its diagonal D, the solve of (D + L) D^-1 (D + L^T) z = r by two sweeps)
    std::vector<double> D(N,1.0);
    for(size_t i = 0; i < N; i++)
    {
        if(!free_[i]) continue;
        double d = diag[i];
        for(int k : {0,2,4}) { long long j = nb(i,k); if(j >= 0 && free_[(size_t)j]) { double c = (*cc[k])[i]; d -= c * c / D[(size_t)j]; } }
        D[i] = d > 1e-12 * diag[i]? d : diag[i];
    }
    std::vector<double> w(N,0.0);
    auto precond = [&](const std::vector<double> & r_, std::vector<double> & z_)
    {
        for(size_t i = 0; i < N; i++)
        {
            if(!free_[i]) { w[i] = 0; continue; }
            double s = r_[i];
            for(int k : {0,2,4}) { long long j = nb(i,k); if(j >= 0 && free_[(size_t)j]) s += (*cc[k])[i] * w[(size_t)j]; }
            w[i] = s / D[i];
        }
        for(long long ii = (long long)(N) - 1; ii >= 0; ii--)
        {
            size_t i = (size_t)(ii);
            if(!free_[i]) { z_[i] = 0; continue; }
            double s = 0;
            for(int k : {1,3,5}) { long long j = nb(i,k); if(j >= 0 && free_[(size_t)j]) s += (*cc[k])[i] * z_[(size_t)j]; }
            z_[i] = w[i] + s / D[i];
        }
    };
    int nsteps = steady? 1 : std::max(1,steps);
    std::vector<double> b(N), r(N), z(N), p(N), q(N);
    for(int st = 0; st < nsteps; st++)
    {
        for(size_t i = 0; i < N; i++)
        {
            if(!free_[i]) { b[i] = 0; continue; }
            double s = a.source[i] + stor[i] * h[i] + (drained(i)? a.drain_cond[i] * a.drain[i] : 0.0);
            for(int k = 0; k < 6; k++) { long long j = nb(i,k); if(j >= 0 && !free_[(size_t)j] && a.Active((size_t)j)) s += (*cc[k])[i] * h[(size_t)j]; }
            b[i] = s;
        }
        //(preconditioned conjugate gradients from the current heads)
        Ax(h,q);
        double rr = 0, bb = 0;
        for(size_t i = 0; i < N; i++) { r[i] = free_[i]? b[i] - q[i] : 0.0; bb += b[i] * b[i]; }
        precond(r,z);
        for(size_t i = 0; i < N; i++) { p[i] = z[i]; rr += r[i] * z[i]; }
        double bn = std::sqrt(std::max(bb,1e-30));
        int it = 0;
        double rn = 0;
        for(; it < max_iter; it++)
        {
            Ax(p,q);
            double pq = 0;
            for(size_t i = 0; i < N; i++) pq += p[i] * q[i];
            if(std::fabs(pq) < 1e-300) break;
            double al = rr / pq, r2 = 0, nr = 0;
            for(size_t i = 0; i < N; i++) { if(!free_[i]) continue; h[i] += al * p[i]; r[i] -= al * q[i]; nr += r[i] * r[i]; }
            precond(r,z);
            for(size_t i = 0; i < N; i++) r2 += r[i] * z[i];
            rn = std::sqrt(nr);
            if(rn <= tol * bn) { it++; break; }
            double be = r2 / rr;
            rr = r2;
            for(size_t i = 0; i < N; i++) p[i] = z[i] + be * p[i];
        }
        res.balance.iterations += it;
        res.balance.residual = rn / bn;
    }
    //(the balance and the Darcy velocities)
    res.head = h;
    res.vx.assign(N,NAN); res.vy.assign(N,NAN); res.vz.assign(N,NAN);
    GroundwaterBalance & B = res.balance;
    for(size_t i = 0; i < N; i++)
    {
        if(!a.Active(i)) { res.head[i] = NAN; continue; }
        int l = (int)(i / ((size_t)(a.cols) * a.rows));
        double t = a.dz[(size_t)l];
        if(free_[i])
        {
            if(a.source[i] > 0) { if(l == 0) B.recharge += a.source[i]; else B.wells_in += a.source[i]; } else B.wells_out -= a.source[i];
            if(drained(i)) B.seepage += a.drain_cond[i] * (h[i] - a.drain[i]);
            B.storage += stor[i] * (a.head0[i] - h[i]) * (steady? 0.0 : 1.0);
        }else
        {
            //(the flow from the free neighbours into a fixed cell)
            for(int k = 0; k < 6; k++) { long long j = nb(i,k); if(j < 0 || !free_[(size_t)j]) continue; double f = (*cc[k])[i] * (h[(size_t)j] - h[i]); if(f > 0) B.fixed_out += f; else B.fixed_in -= f; }
        }
        //(Darcy velocity from the flows over the faces, m/day: positive east, north, up)
        auto flow = [&](int k) { long long j = nb(i,k); return j >= 0 && a.Active((size_t)j)? (*cc[k])[i] * (h[i] - h[(size_t)j]) : 0.0; };
        res.vx[i] = 0.5 * (flow(1) - flow(0)) / (a.dy * t);
        res.vy[i] = 0.5 * (flow(2) - flow(3)) / (a.dx * t);
        res.vz[i] = 0.5 * (flow(4) - flow(5)) / (a.dx * a.dy);
    }
    return res;
}

// with seepage: drains at the top of the top layer (the terrain), on where the head rises above it, with a conductance
// of the vertical conductivity over half a layer times the area of the cell (water seeps out to springs, streams and
// wet valleys); the set of seeping cells is iterated until it stays the same
inline GroundwaterResult GroundwaterFlowSeepage(Aquifer a, const std::vector<double> & top, double dt, int steps, int * seeping = nullptr, int rounds = 50)
{
    size_t N = a.N(), n2 = (size_t)(a.rows) * a.cols;
    a.drain.assign(N,NAN); a.drain_cond.assign(N,0.0); a.drain_on.assign(N,0);
    for(size_t k = 0; k < n2; k++) if(std::isfinite(top[k]) && a.Active(k)) { a.drain[k] = top[k]; a.drain_cond[k] = a.kv[k] * a.dx * a.dy / std::max(0.01,0.5 * a.dz[0]); }
    GroundwaterResult r;
    //(all drains start on: the heads of the first round then lie at or below the surface, and the rounds after it switch
    // off the drains where the head lies below the surface, which takes far fewer rounds than switching them on one
    // front at a time from a low start)
    for(size_t k = 0; k < n2; k++) if(std::isfinite(a.drain[k])) a.drain_on[k] = (dt <= 0 || (std::isfinite(a.head0[k]) && a.head0[k] > a.drain[k]))? 1 : 0;
    int used = 0;
    for(int round = 0; round < rounds; round++)
    {
        r = GroundwaterFlow(a,dt,steps,5000,1e-7);
        //(the next round starts from these heads in a steady state; a transient run keeps its starting heads)
        if(dt <= 0) for(size_t i = 0; i < N; i++) if(std::isfinite(r.head[i])) a.head0[i] = r.head[i];
        used = round + 1;
        int changed = 0;
        for(size_t k = 0; k < n2; k++)
        {
            if(!std::isfinite(a.drain[k]) || !std::isfinite(r.head[k])) continue;
            char on = r.head[k] > a.drain[k]? 1 : 0;
            if(on != a.drain_on[k]) { a.drain_on[k] = on; changed++; }
        }
        //(a few cells that switch back and forth on a seepage face do not change the result)
        if(changed <= std::max<size_t>(0,n2 / 2000)) break;
    }
    r.balance.seepage_rounds = used;
    if(seeping) { *seeping = 0; for(size_t k = 0; k < n2; k++) *seeping += a.drain_on[k]; }
    return r;
}

}

#endif
