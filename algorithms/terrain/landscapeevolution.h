#ifndef FHALG_LANDSCAPEEVOLUTION_H
#define FHALG_LANDSCAPEEVOLUTION_H

/*
 * The evolution of a landscape over years to millennia (in the spirit of r.landscape.evol, written anew):
 *  - water: multiple flow directions (Freeman 1991, the share of a neighbour by its slope to the power 1.1) from every
 *    cell to its lower neighbours, the cells taken from high to low; pits pass their water to their lowest neighbour
 *  - rivers: the sediment that a cell can carry grows with the discharge and the slope (transport capacity
 *    Kt q^m S^n, q the flow per unit width); a cell takes up sediment where it carries less than it can (limited by
 *    the erodibility of the soil, Ke q^m S^n), and drops it where it carries more (all of the excess, or a share
 *    where the slope is gentle); so channels cut in and fans and floodplains build up
 *  - hillslopes: soil creep as diffusion of the elevation (D the creep coefficient, m2/yr), solved in explicit sub
 *    steps that stay stable
 *  - uplift (m/yr) and a fixed base level at the edges of the grid (or where the outlet mask says)
 * Every step returns the change of the elevation, so the results can be animated (the animation framework).
 */

#include <vector>
#include <cmath>
#include <algorithm>
#include <numeric>
#include "../grid.h"

namespace fhalg
{

struct EvolutionOptions
{
    double years_per_step = 10.0;
    double rain = 0.8;                    // effective runoff (m/yr) that makes the discharge
    double kt = 0.01;                     // transport capacity coefficient
    double ke = 0.002;                    // erodibility (detachment) coefficient
    double m = 1.5, n = 1.3;              // exponents of the unit discharge and the slope
    double creep = 0.01;                  // m2/yr
    double uplift = 0.0;                  // m/yr
    double max_change = 1.0;              // largest change of a cell in one step (m), for stability
    bool fixed_edges = true;              // the edges keep their elevation (base level)
};

struct EvolutionStep { Grid change, erosion, deposition, flux; };

// the multiple flow fractions of a cell to its 8 neighbours (sum 1; all 0: an outlet or a flat)
inline int FlowFractions(const Grid & z, int r, int c, double * f)
{
    double sum = 0;
    int lowest = -1;
    double lz = z.at(r,c);
    for(int k = 0; k < 8; k++)
    {
        f[k] = 0;
        int rr = r + N8R[k], cc = c + N8C[k];
        if(!z.ok(rr,cc)) continue;
        double d = N8D[k] * 0.5 * (z.dx + z.dy);
        double s = (z.at(r,c) - z.at(rr,cc)) / d;
        if(z.at(rr,cc) < lz) { lz = z.at(rr,cc); lowest = k; }
        if(s > 0) { f[k] = std::pow(s,1.1) * (N8D[k] > 1.1? 0.354 : 0.5); sum += f[k]; }
    }
    if(sum > 0) { for(int k = 0; k < 8; k++) f[k] /= sum; return 1; }
    if(lowest >= 0) { f[lowest] = 1.0; return 1; }
    return 0;
}

inline EvolutionStep EvolveStep(Grid & z, const EvolutionOptions & o, const Grid * erodibility = nullptr, const Grid * outlets = nullptr)
{
    int R = z.rows, C = z.cols;
    size_t N = (size_t)(R) * C;
    double cell = 0.5 * (z.dx + z.dy), area = z.dx * z.dy, dt = o.years_per_step;
    EvolutionStep st;
    st.change = z.like(0.0f); st.erosion = z.like(0.0f); st.deposition = z.like(0.0f); st.flux = z.like(0.0f);
    auto fixed = [&](int r, int c) { if(outlets && std::isfinite(outlets->at(r,c)) && outlets->at(r,c) > 0) return true; return o.fixed_edges && (r == 0 || c == 0 || r == R - 1 || c == C - 1); };
    //(the cells from high to low)
    std::vector<size_t> order;
    for(size_t i = 0; i < N; i++) if(std::isfinite(z.v[i])) order.push_back(i);
    std::sort(order.begin(),order.end(),[&](size_t a, size_t b) { return z.v[a] > z.v[b]; });
    std::vector<double> q(N,0.0), qs(N,0.0), dz(N,0.0);
    for(size_t i : order) q[i] = o.rain * area;               // m3/yr of every cell itself
    double f[8];
    for(size_t i : order)
    {
        int r = (int)(i / C), c = (int)(i % C);
        //(the slope: the steepest descent; the unit discharge: the flow over the width of a cell)
        double s = 0;
        for(int k = 0; k < 8; k++) { int rr = r + N8R[k], cc = c + N8C[k]; if(z.ok(rr,cc)) s = std::max(s,(double)(z.at(r,c) - z.at(rr,cc)) / (N8D[k] * cell)); }
        double qw = q[i] / cell;
        double cap = o.kt * std::pow(qw,o.m) * std::pow(s,o.n) * cell;          // m3/yr
        double ke = o.ke * (erodibility && std::isfinite(erodibility->v[i])? erodibility->v[i] : 1.0);
        double det = ke * std::pow(qw,o.m) * std::pow(s,o.n) * cell;           // m3/yr the soil can give
        double in = qs[i], out = in;
        if(fixed(r,c)) { st.flux.v[i] = (float)(in); continue; }             //(the base level takes all)
        if(in < cap)
        {
            double e = std::min(cap - in,det);
            e = std::min(e,o.max_change * area / dt);
            dz[i] -= e * dt / area;
            out = in + e;
            st.erosion.v[i] = (float)(e * dt / area);
        }else
        {
            double d = in - cap;
            d = std::min(d,o.max_change * area / dt);
            dz[i] += d * dt / area;
            out = in - d;
            st.deposition.v[i] = (float)(d * dt / area);
        }
        st.flux.v[i] = (float)(out);
        if(FlowFractions(z,r,c,f))
            for(int k = 0; k < 8; k++) if(f[k] > 0) { size_t j = (size_t)(r + N8R[k]) * C + (c + N8C[k]); q[j] += f[k] * q[i]; qs[j] += f[k] * out; }
    }
    //(soil creep: explicit diffusion in stable sub steps)
    if(o.creep > 0)
    {
        double h2 = std::min(z.dx,z.dy) * std::min(z.dx,z.dy);
        int sub = std::max(1,(int)(std::ceil(4.0 * o.creep * dt / h2 / 0.9)));
        double sdt = dt / sub;
        std::vector<double> h(N);
        for(size_t i = 0; i < N; i++) h[i] = std::isfinite(z.v[i])? z.v[i] + dz[i] : NAN;
        std::vector<double> nh = h;
        for(int k = 0; k < sub; k++)
        {
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                size_t i = (size_t)(r) * C + c;
                if(!std::isfinite(h[i]) || fixed(r,c)) continue;
                auto at = [&](int rr, int cc) { if(rr < 0 || cc < 0 || rr >= R || cc >= C) return h[i]; double v = h[(size_t)(rr) * C + cc]; return std::isfinite(v)? v : h[i]; };
                double lap = (at(r,c - 1) - 2 * h[i] + at(r,c + 1)) / (z.dx * z.dx) + (at(r - 1,c) - 2 * h[i] + at(r + 1,c)) / (z.dy * z.dy);
                nh[i] = h[i] + o.creep * sdt * lap;
            }
            h.swap(nh);
            nh = h;
        }
        for(size_t i = 0; i < N; i++) if(std::isfinite(z.v[i])) dz[i] = h[i] - z.v[i];
    }
    for(size_t i = 0; i < N; i++)
    {
        if(!std::isfinite(z.v[i])) continue;
        int r = (int)(i / C), c = (int)(i % C);
        double u = fixed(r,c)? 0.0 : o.uplift * dt;
        st.change.v[i] = (float)(dz[i] + u);
        z.v[i] = (float)(z.v[i] + dz[i] + u);
    }
    return st;
}

}

#endif
