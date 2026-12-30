#ifndef MPFLOWDEBRIS_H
#define MPFLOWDEBRIS_H

/**
 * The script function FlowDebris: water and solids with their own depth and velocity as maps, moved for a time by the
 * multiphase solver (mpsolver.h). Without solids it is a step of the shallow water equations.
 */

#include "mpsolver.h"
#include "map/map.h"
#include <memory>
#include <vector>

namespace mp
{

// h, vx, vy: depth of the water (m) and its velocity (m/s); hs, vxs, vys: the same for the solids; ifa: the friction angle of
// the solids (radians), rs: their grain size (m), d: their density (kg/m3); n: Manning's n; drag: a factor for the drag between
// water and solids (0: none). Returns {h, vx, vy, hs, vxs, vys, ifa, rs, d} after dt seconds. The friction angle moves with
// the solids. Grain size and density are one value for the whole flow: the mean of the maps by the amount of solids.
inline std::vector<GeoMapf *> FlowDebris(GeoMapf * dem, GeoMapf * n, GeoMapf * h, GeoMapf * vx, GeoMapf * vy, GeoMapf * hs, GeoMapf * vxs,
                                         GeoMapf * vys, GeoMapf * ifa, GeoMapf * rs, GeoMapf * d, float drag, float dt, float courant)
{
    const int R = dem->nrRows(), C = dem->nrCols();
    const std::vector<GeoMapf *> inputs = {h,vx,vy,hs,vxs,vys,ifa,rs,d};
    auto check = [&](const GeoMapf * m)
    {
        if(m->nrRows() == R && m->nrCols() == C) return;
        FF_SERROR("FlowDebris: the maps do not have the same number of rows and columns");
        throw -1;
    };
    check(n);
    for(const GeoMapf * m : inputs) check(m);
    auto at = [](const GeoMapf * m, int r, int c) { const float v = m->data[r][c]; return pcr::isMV(v) || !std::isfinite(v)? 0.0 : (double)(v); };
    auto depth = [&](const GeoMapf * m, int r, int c) { return std::max(0.0,at(m,r,c)); };

    MPSolver s;
    double solids = 0.0, tan_sum = 0.0, size_sum = 0.0, density_sum = 0.0;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        const double w = depth(hs,r,c);
        solids += w; tan_sum += w * std::tan(at(ifa,r,c)); size_sum += w * at(rs,r,c); density_sum += w * at(d,r,c);
    }
    if(solids > 0.0)
    {
        s.p.mu_s = tan_sum / solids;
        s.p.grains.size = std::max(1e-6,size_sum / solids);
        s.p.grains.density = std::max(s.p.rho_f,density_sum / solids);
    }
    s.p.use_mu_I = false;
    s.p.alpha_max = 1.0;                             // solids can come without water
    s.p.drag = std::max(0.0f,drag);
    s.p.cfl = std::clamp((double)(courant),0.01,0.45);
    s.Init(R,C,std::fabs(dem->cellSizeX()),std::fabs(dem->cellSizeY()));
    s.rough.assign(s.h.size(),0.0);
    if(solids > 0.0) { s.hdu.assign(s.h.size(),0.0); s.hdv.assign(s.h.size(),0.0); }
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        const size_t i = s.Id(r,c);
        if(pcr::isMV(dem->data[r][c])) { s.active[i] = 0; continue; }
        s.z[i] = dem->data[r][c];
        s.rough[i] = depth(n,r,c);
        const double hw = depth(h,r,c), hd = depth(hs,r,c), all = hw + hd;
        if(all <= 0.0) continue;
        s.SetMaterial(r,c,all,hd / all);
        if(hd > 0.0) s.SetProperty(MP_MU,r,c,std::tan(at(ifa,r,c)));
        const double Xs = hd * s.p.grains.density / (hd * s.p.grains.density + hw * s.p.rho_f), Xf = 1.0 - Xs;
        const double wu = at(vx,r,c), wv = at(vy,r,c), su = at(vxs,r,c), sv = at(vys,r,c);
        s.hu[i] = all * (Xs * su + Xf * wu); s.hv[i] = all * (Xs * sv + Xf * wv);
        if(hd > 0.0 && hw > 0.0) { s.hdu[i] = all * (su - wu); s.hdv[i] = all * (sv - wv); }
    }
    s.RunTo(dt);

    std::vector<GeoMapf *> out;
    for(GeoMapf * m : inputs) out.push_back(m->GetCopy());
    #pragma omp parallel for
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        const size_t i = s.Id(r,c);
        if(!s.active[i]) continue;
        const double all = s.h[i], hd = s.hs[i], a = all > 0.0? hd / all : 0.0;
        const double u = all > 0.0? s.hu[i] / all : 0.0, v = all > 0.0? s.hv[i] / all : 0.0;
        const double du = s.hdu.empty() || all <= 0.0? 0.0 : s.hdu[i] / all, dv = s.hdv.empty() || all <= 0.0? 0.0 : s.hdv[i] / all;
        const double Xs = a * s.p.grains.density / (s.p.rho_f * s.DensityAt(s,i)), Xf = 1.0 - Xs;
        const bool water = all - hd > s.p.h_dry, grains = hd > s.p.h_dry;
        const double values[] = {all - hd,water? u - Xs * du : 0.0,water? v - Xs * dv : 0.0,hd,grains? u + Xf * du : 0.0,grains? v + Xf * dv : 0.0,
                                 std::atan(s.PropertyAt(MP_MU,s,i)),s.p.grains.size,s.p.grains.density};
        const size_t count = grains? out.size() : 6;      // without solids the material stays as given
        for(size_t k = 0; k < count; k++) out[k]->data[r][c] = (float)(values[k]);
    }
    return out;
}

}

#endif // MPFLOWDEBRIS_H
