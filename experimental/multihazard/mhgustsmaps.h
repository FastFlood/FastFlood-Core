#ifndef MHGUSTSMAPS_H
#define MHGUSTSMAPS_H

/**
 * EXPERIMENTAL (fhexp::multihazard): the gust mode on maps. A box of the lattice Boltzmann LES (mhgusts.h), aligned
 * with the wind, over a part of an elevation model and its buildings, driven by the RANS wind field
 * (model/fastwind/rans): the RANS profile and turbulence at the upwind edge of the box flow into it. The results are
 * maps on the grid of the elevation, inside the box: the mean speed, the gust (the largest 3 s mean), the gust factor
 * and the turbulence intensity at the sample height.
 */

#include "mhgusts.h"
#include "../../model/fastwind/rans/fwransmaps.h"
#include "map/map.h"
#include <memory>
#include <string>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace fhexp
{
namespace multihazard
{

struct GustMapInputs
{
    const GeoMapf * dem = nullptr;
    const GeoMapf * buildings = nullptr;   // heights above the terrain (m; nullptr: none)
    double speed = 20.0, direction = 270.0;  // the wind at 10 m: speed, where it comes from (degrees)
    double cx = 0, cy = 0;                 // the centre of the box (map units; both 0: the centre of the map)
    double length = 1000.0, width = 600.0; // m, along and across the wind
    double top = 200.0;                    // m above the highest ground of the box
    GustParams lbm;                        // dl, spinup, sample, z0, ...: nx, ny, nz are set from the box
    bool rans = true;                      // the inflow from the RANS field (else the log law)
    int rans_coarsen = 0;                  // 0: from dl
    std::function<bool(const std::function<bool(fhcompute::Device &, std::string &)> &, std::string &)> gpu;   // for the RANS
};

struct GustMapResults
{
    std::unique_ptr<GeoMapf> mean, gust, factor, intensity;
    std::string error, log;
    int nx = 0, ny = 0, nz = 0;
    double dt = 0;
    long long steps = 0;
};

inline GustMapResults RunGustsOnMaps(const GustMapInputs & in, const std::function<bool(double)> & progress = nullptr)
{
    GustMapResults res;
    const GeoMapf * dem = in.dem;
    if(!dem) { res.error = "No elevation model"; return res; }
    int R = dem->nrRows(), C = dem->nrCols();
    double cdx = dem->cellSizeX(), cdy = dem->cellSizeY();
    double cx = in.cx, cy = in.cy;
    if(cx == 0.0 && cy == 0.0) { cx = dem->west() + 0.5 * C * cdx; cy = dem->north() + 0.5 * R * cdy; }
    GustParams p = in.lbm;
    p.speed = in.speed;
    p.nx = std::max(16,(int)(std::lround(in.length / p.dl)));
    p.ny = std::max(8,(int)(std::lround(in.width / p.dl)));
    // the axes of the box: along the wind (where it goes) and across
    double th = in.direction * M_PI / 180.0;
    double ax = -std::sin(th), ay = -std::cos(th);
    double bx = -ay, by = ax;
    auto mapxy = [&](double i, double j, double & X, double & Y)
    {
        X = cx + (i + 0.5 - 0.5 * p.nx) * p.dl * ax + (j + 0.5 - 0.5 * p.ny) * p.dl * bx;
        Y = cy + (i + 0.5 - 0.5 * p.nx) * p.dl * ay + (j + 0.5 - 0.5 * p.ny) * p.dl * by;
    };
    auto sample = [&](const GeoMapf * m, double X, double Y, bool nearest, double & v) -> bool
    {
        double fc = (X - m->west()) / cdx - 0.5, fr = (Y - m->north()) / cdy - 0.5;
        if(fc < 0 || fr < 0 || fc > C - 1 || fr > R - 1) return false;
        if(nearest)
        {
            float x = m->data[(int)(std::lround(fr))][(int)(std::lround(fc))];
            if(pcr::isMV(x) || !std::isfinite(x)) return false;
            v = x; return true;
        }
        int c0 = std::min((int)(fc),C - 2), r0 = std::min((int)(fr),R - 2);
        double a = fc - c0, b = fr - r0;
        float z00 = m->data[r0][c0], z01 = m->data[r0][c0 + 1], z10 = m->data[r0 + 1][c0], z11 = m->data[r0 + 1][c0 + 1];
        for(float z : {z00,z01,z10,z11}) if(pcr::isMV(z) || !std::isfinite(z)) return false;
        v = (1 - a) * (1 - b) * z00 + a * (1 - b) * z01 + (1 - a) * b * z10 + a * b * z11;
        return true;
    };
    std::vector<double> zg((size_t)(p.nx) * p.ny,0.0), bh((size_t)(p.nx) * p.ny,0.0);
    double zlo = 1e30, zhi = -1e30;
    int outside = 0;
    for(int j = 0; j < p.ny; j++) for(int i = 0; i < p.nx; i++)
    {
        double X, Y, z;
        mapxy(i,j,X,Y);
        if(!sample(dem,X,Y,false,z)) { outside++; z = 1e30; }
        zg[(size_t)(j) * p.nx + i] = z;
        if(z < 1e29) { zlo = std::min(zlo,z); zhi = std::max(zhi,z); }
        double b = 0;
        if(in.buildings && sample(in.buildings,X,Y,true,b) && b > 0.0) bh[(size_t)(j) * p.nx + i] = b;
    }
    if(zhi < zlo) { res.error = "The box is outside the elevation model"; return res; }
    if(outside > 0) res.log += std::to_string(outside) + " columns of the box are outside the map or on no data: the lowest ground there\n";
    for(double & z : zg) z = z > 1e29? 0.0 : z - zlo;
    p.nz = std::max(8,(int)(std::ceil((zhi - zlo + in.top) / p.dl)) + 1);
    //the inflow: the RANS profile and turbulence at the middle of the upwind edge
    std::vector<double> prof, sig;
    if(in.rans)
    {
        fwrans::RansParams P;
        P.speed = in.speed; P.direction = in.direction; P.z0 = p.z0;
        P.max_iterations = 2000;
        // a top well above the ridges: a low lid squeezes the wind over them
        P.top = std::max(300.0,0.5 * (zhi - zlo) + in.top);
        fwrans::RansOnMaps run;
        run.gpu = in.gpu;
        // columns of at least 75 m: the RANS gives only the inflow profile and its turbulence, which vary over the scale of
        // the hills, and a finer RANS grid would cost more than the gusts themselves
        int co = in.rans_coarsen > 0? in.rans_coarsen : std::max(1,(int)(std::lround(std::max(p.dl,75.0) / std::fabs(cdx))));
        // the RANS runs on a window around the box, not on the whole map: the inflow needs only the terrain upwind;
        // the margin is half the box and at least 1.5 km, so the wind has crossed the hills before it
        GeoMapf dwin, bwin;
        const GeoMapf * rdem = dem, * rbld = in.buildings;
        int wr0 = 0, wc0 = 0;
        {
            double margin = std::max(1500.0,0.5 * std::max(in.length,in.width));
            double xlo = 1e300, xhi = -1e300, ylo = 1e300, yhi = -1e300;
            for(double i : {0.0,(double)(p.nx - 1)}) for(double j : {0.0,(double)(p.ny - 1)})
            {
                double X, Y;
                mapxy(i,j,X,Y);
                xlo = std::min(xlo,X); xhi = std::max(xhi,X); ylo = std::min(ylo,Y); yhi = std::max(yhi,Y);
            }
            auto col = [&](double X) { return std::clamp((int)(std::floor((X - dem->west()) / cdx)),0,C - 1); };
            auto row = [&](double Y) { return std::clamp((int)(std::floor((Y - dem->north()) / cdy)),0,R - 1); };
            int c0 = col(xlo - margin), c1 = col(xhi + margin);
            int r0 = std::min(row(ylo - margin),row(yhi + margin)), r1 = std::max(row(ylo - margin),row(yhi + margin));
            int nr = r1 - r0 + 1, nc = c1 - c0 + 1;
            if((size_t)(nr) * nc < 0.8 * (double)(R) * C && nr >= 8 && nc >= 8)
            {
                auto window = [&](const GeoMapf * m, GeoMapf & w)
                {
                    MaskedRaster<float> d((size_t)(nr),(size_t)(nc),dem->north() + r0 * cdy,dem->west() + c0 * cdx,cdx,cdy);
                    for(int r = 0; r < nr; r++) for(int c = 0; c < nc; c++) d[r][c] = m->data[r0 + r][c0 + c];
                    w = GeoMapf(std::move(d));
                    w.m_projection = m->m_projection;
                };
                window(dem,dwin); rdem = &dwin; wr0 = r0; wc0 = c0;
                if(in.buildings && in.buildings->nrRows() == R && in.buildings->nrCols() == C) { window(in.buildings,bwin); rbld = &bwin; }
                res.log += "RANS on a window of " + std::to_string(nr) + " x " + std::to_string(nc) + " cells around the box\n";
            }
        }
        if(!run.Run(rdem,rbld,nullptr,P,co)) { res.error = "The RANS field: " + run.error; return res; }
        res.log += "RANS on the " + run.device + ": " + std::to_string(run.s.iterations) + " iterations\n";
        double X, Y;
        mapxy(0.0,0.5 * p.ny - 0.5,X,Y);
        int c = std::clamp((int)(std::floor((X - dem->west()) / cdx)),0,C - 1), r = std::clamp((int)(std::floor((Y - dem->north()) / cdy)),0,R - 1);
        // the cell in the maps of the RANS run: of the window, when it ran on one
        r = std::clamp(r - wr0,0,rdem->nrRows() - 1); c = std::clamp(c - wc0,0,rdem->nrCols() - 1);
        double g0 = zg[(size_t)(p.ny / 2) * p.nx];
        // the RANS profile in the surface layer, to 100 m above the ground; above it the log law from there: the RANS
        // grid is coarse aloft, and only the air near the ground makes the gusts that matter
        const double hcap = 100.0;
        double u_cap = -1.0, s_cap = 0.0;
        for(int k = 0; k < p.nz; k++)
        {
            double hag = (k - 0.5) * p.dl - g0;
            if(hag <= 0.0) { prof.push_back(0.0); sig.push_back(0.0); continue; }
            if(hag > hcap && u_cap >= 0.0)
            {
                prof.push_back(u_cap * std::log((hag + p.z0) / p.z0) / std::log((hcap + p.z0) / p.z0));
                sig.push_back(s_cap);
                continue;
            }
            if(hag > hcap)
            {
                fwrans::RansOnMaps::Level L = run.At(hcap);
                float s = L.speed->data[r][c], ti = L.turbulence->data[r][c];
                u_cap = (pcr::isMV(s) || !std::isfinite(s))? in.speed : s;
                s_cap = (pcr::isMV(ti) || !std::isfinite(ti))? 0.1 * u_cap : u_cap * ti;
                prof.push_back(u_cap * std::log((hag + p.z0) / p.z0) / std::log((hcap + p.z0) / p.z0));
                sig.push_back(s_cap);
                continue;
            }
            fwrans::RansOnMaps::Level L = run.At(hag);
            float s = L.speed->data[r][c], ti = L.turbulence->data[r][c];
            bool bad = pcr::isMV(s) || !std::isfinite(s);
            prof.push_back(bad? 0.0 : s);
            sig.push_back(bad || pcr::isMV(ti) || !std::isfinite(ti)? 0.0 : s * ti);
        }
    }
    GustLBM L;
    if(std::getenv("FH_GUST_DEBUG")) for(size_t k = 0; k < prof.size(); k++) res.log += "profile " + std::to_string(k) + ": " + std::to_string(prof[k]) + " " + std::to_string(sig[k]) + "\n";
    L.Setup(p,zg,prof,sig,bh);
    res.nx = p.nx; res.ny = p.ny; res.nz = p.nz; res.dt = L.dt;
    res.log += "Gust box of " + std::to_string(p.nx) + " x " + std::to_string(p.ny) + " x " + std::to_string(p.nz) + " cells of " + std::to_string((int)(p.dl)) + " m, " +
               std::to_string((long long)(std::ceil((p.spinup + p.sample) / L.dt))) + " steps of " + std::to_string(L.dt) + " s\n";
    if(!L.Run(progress)) { res.error = "Cancelled"; return res; }
    res.steps = L.steps;
    //the maps: every cell of the elevation inside the box takes its column
    res.mean.reset(dem->GetCopy0()); res.gust.reset(dem->GetCopy0()); res.factor.reset(dem->GetCopy0()); res.intensity.reset(dem->GetCopy0());
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        double X = dem->west() + (c + 0.5) * cdx - cx, Y = dem->north() + (r + 0.5) * cdy - cy;
        double fi = (X * ax + Y * ay) / p.dl + 0.5 * p.nx - 0.5, fj = (X * bx + Y * by) / p.dl + 0.5 * p.ny - 0.5;
        int i = (int)(std::lround(fi)), j = (int)(std::lround(fj));
        bool in_box = i >= 2 && j >= 0 && i < p.nx - 2 && j < p.ny;
        double m = 0, sd = 0, g = 0;
        if(in_box) L.Stats(i,j,m,sd,g);
        if(!in_box || m <= 0.0 || bh[(size_t)(j) * p.nx + i] > 0.0)
        {
            pcr::setMV(res.mean->data[r][c]); pcr::setMV(res.gust->data[r][c]); pcr::setMV(res.factor->data[r][c]); pcr::setMV(res.intensity->data[r][c]);
            continue;
        }
        res.mean->data[r][c] = (float)(m); res.gust->data[r][c] = (float)(g);
        res.factor->data[r][c] = (float)(g / m); res.intensity->data[r][c] = (float)(sd / m);
    }
    return res;
}

}
}

#endif // MHGUSTSMAPS_H
