#ifndef TSSOURCE_H
#define TSSOURCE_H

/*
 * The sources of a tsunami, as the change of the sea floor and of the sea surface at the start:
 *
 *  - an earthquake: a rectangular fault (or several along a trench) with uniform slip, its displacement of the surface
 *    by Okada (1985, tsokada.h). From the magnitude alone the size and the slip follow the scaling of subduction
 *    interface events (Strasser et al. 2010: log10 L = -2.477 + 0.585 Mw, log10 W = -0.882 + 0.351 Mw, km), the width
 *    limited to the seismogenic interface (down to 50 km), the slip D = M0 / (mu L W) with M0 = 10^(1.5 Mw + 9.1) N m.
 *    The sea surface follows the sea floor: its vertical motion, plus the horizontal motion of a sloping floor
 *    (Tanioka and Satake 1996: -u . grad z), smoothed through the water column (Kajiura 1963: a kernel
 *    1 / cosh(pi r / 2h) of the depth h over the source, which keeps the volume)
 *  - a crater (an impact, an explosion, a caldera): a parabolic cavity of a depth and radius, with a rim that holds a
 *    share of its volume
 *  - a landslide: released material (a mixture of solids and water) that the multiphase solver moves; it makes its own
 *    waves where it enters or moves in the water (tsmodel.h)
 *  - a map of the displacement given by the user
 *
 * Maps are on a projected grid in meters (the grid of the model); positions of sources are given in longitude and
 * latitude and transformed to it.
 */

#include "tsokada.h"
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <functional>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace ts
{

constexpr double TS_DEG = M_PI / 180.0;

// an earthquake (positions in degrees, depths and sizes in km, slip in m)
struct Quake
{
    double lon = 0.0, lat = 0.0;          // the centroid (its projection on the surface)
    double depth_km = 20.0;               // the depth of the centroid
    double strike = 0.0, dip = 15.0, rake = 90.0;
    double mw = 8.5;
    double length_km = 0.0, width_km = 0.0, slip_m = 0.0;   // 0: from the scaling
    double mu = 3.0e10;                   // rigidity (Pa)
    double max_depth_km = 50.0;           // the bottom of the seismogenic interface
    double top_min_km = 1.0;              // the top edge stays below this depth

    // the size and slip of the fault (filled in when they are 0); the report of how they were chosen
    std::string Complete()
    {
        std::string how;
        double m0 = std::pow(10.0,1.5 * mw + 9.1);
        if(length_km <= 0.0) { length_km = std::pow(10.0,-2.477 + 0.585 * mw); how += "length from Mw (Strasser 2010)"; }
        if(width_km <= 0.0)
        {
            width_km = std::pow(10.0,-0.882 + 0.351 * mw);
            double wmax = (max_depth_km - top_min_km) / std::max(0.05,std::sin(dip * TS_DEG));
            if(width_km > wmax) { width_km = wmax; how += std::string(how.empty()? "" : ", ") + "width limited by the 50 km interface"; }
            else how += std::string(how.empty()? "" : ", ") + "width from Mw";
        }
        if(slip_m <= 0.0) { slip_m = m0 / (mu * length_km * 1e3 * width_km * 1e3); how += std::string(how.empty()? "" : ", ") + "slip from the moment"; }
        return how;
    }
    double Moment() const { return mu * length_km * 1e3 * width_km * 1e3 * slip_m; }
};

// a crater: cavity depth and radius (m), the share of its volume in the rim
struct Crater
{
    double lon = 0.0, lat = 0.0;
    double depth = 100.0, radius = 1000.0, rim = 0.5;
};

// a grid in meters: x of column c = x0 + (c + 0.5) dx, y of row r = y0 + (r + 0.5) dy (dy < 0 for north-up maps);
// to_grid: longitude and latitude to x, y of the grid
struct Grid
{
    int nr = 0, nc = 0;
    double x0 = 0, y0 = 0, dx = 1, dy = -1;
    std::function<void(double, double, double &, double &)> to_grid;
    double X(int c) const { return x0 + (c + 0.5) * dx; }
    double Y(int r) const { return y0 + (r + 0.5) * dy; }
};

// the angle (radians) from the north of the grid to the true north at a place (the convergence of the projection)
inline double GridNorthOffset(const Grid & g, double lon, double lat)
{
    double xa, ya, xb, yb;
    g.to_grid(lon,lat,xa,ya);
    g.to_grid(lon,lat + 0.01,xb,yb);
    return std::atan2(xb - xa,yb - ya);
}

// the displacement of the surface by an earthquake on the grid: ux, uy (east and north of the grid) and uz (m)
inline void QuakeDisplacement(const Quake & q_in, const Grid & g, std::vector<float> & ux, std::vector<float> & uy, std::vector<float> & uz)
{
    Quake q = q_in;
    q.Complete();
    size_t n = (size_t)(g.nr) * g.nc;
    ux.assign(n,0.0f); uy.assign(n,0.0f); uz.assign(n,0.0f);
    double cx, cy;
    g.to_grid(q.lon,q.lat,cx,cy);
    double strike = q.strike * TS_DEG + GridNorthOffset(g,q.lon,q.lat);
    double sd = std::sin(q.dip * TS_DEG), cd = std::cos(q.dip * TS_DEG);
    double L = q.length_km * 1e3, W = q.width_km * 1e3;
    //the depths: the centroid, the top edge kept below top_min, the bottom edge (Okada's d)
    double top = q.depth_km * 1e3 - 0.5 * W * sd;
    double shift = 0.0;                               // down-dip shift of the centroid when the top is too shallow
    if(top < q.top_min_km * 1e3) { shift = (q.top_min_km * 1e3 - top) / std::max(0.05,sd); top = q.top_min_km * 1e3; }
    double d = top + W * sd;
    //the axes: s along the strike, and Okada's y (to the left of the strike; the fault dips to the right, -y)
    double sx = std::sin(strike), sy = std::cos(strike);
    double yx = -std::cos(strike), yy = std::sin(strike);
    //the corner of Okada: the centroid's projection is at x = L/2, y = (W/2) cos(dip) from the deep edge line; a shift
    //down-dip moves the fault towards -y
    double ox = cx - 0.5 * L * sx - (0.5 * W * cd - shift * cd) * yx;
    double oy = cy - 0.5 * L * sy - (0.5 * W * cd - shift * cd) * yy;
    double U1 = q.slip_m * std::cos(q.rake * TS_DEG), U2 = q.slip_m * std::sin(q.rake * TS_DEG);
    #pragma omp parallel for schedule(monotonic:dynamic,8)
    for(int r = 0; r < g.nr; r++)
    {
        for(int c = 0; c < g.nc; c++)
        {
            double px = g.X(c) - ox, py = g.Y(r) - oy;
            double x = px * sx + py * sy, y = px * yx + py * yy;
            OkadaDisp u = Okada85(x,y,d,q.dip,L,W,U1,U2,0.0);
            size_t i = (size_t)(r) * g.nc + c;
            // back to the axes of the grid
            ux[i] = (float)(u.ux * sx + u.uy * yx);
            uy[i] = (float)(u.ux * sy + u.uy * yy);
            uz[i] = (float)(u.uz);
        }
    }
}

// the sea floor changes by (ux, uy, uz): the change of its height at a point is uz - u . grad z (Tanioka and Satake)
inline void FloorChange(const Grid & g, const std::vector<double> & z, const std::vector<float> & ux, const std::vector<float> & uy,
                        const std::vector<float> & uz, std::vector<double> & dz, bool horizontal = true)
{
    size_t n = (size_t)(g.nr) * g.nc;
    dz.assign(n,0.0);
    for(int r = 0; r < g.nr; r++) for(int c = 0; c < g.nc; c++)
    {
        size_t i = (size_t)(r) * g.nc + c;
        double v = uz[i];
        if(horizontal)
        {
            int c0 = std::max(0,c - 1), c1 = std::min(g.nc - 1,c + 1), r0 = std::max(0,r - 1), r1 = std::min(g.nr - 1,r + 1);
            double dzdx = (z[(size_t)(r) * g.nc + c1] - z[(size_t)(r) * g.nc + c0]) / ((c1 - c0) * g.dx);
            double dzdy = (z[(size_t)(r1) * g.nc + c] - z[(size_t)(r0) * g.nc + c]) / ((r1 - r0) * g.dy);
            if(c1 > c0 && r1 > r0) v -= ux[i] * dzdx + uy[i] * dzdy;
        }
        dz[i] = v;
    }
}

// Kajiura's smoothing of the change of the floor into the change of the sea surface, for a water depth h: a separable
// kernel 1 / cosh(pi x / 2h) (normalized, so the volume stays); cells of land (depth <= 0) keep their own change
inline void Kajiura(const Grid & g, const std::vector<double> & depth, const std::vector<double> & dz, std::vector<double> & eta)
{
    size_t n = (size_t)(g.nr) * g.nc;
    eta = dz;
    // the depth of the source: the median depth where the floor moves more than a hundredth of its largest change
    double mx = 0.0;
    for(size_t i = 0; i < n; i++) mx = std::max(mx,std::fabs(dz[i]));
    if(mx <= 0.0) return;
    std::vector<double> ds;
    for(size_t i = 0; i < n; i++) if(depth[i] > 0.0 && std::fabs(dz[i]) > 0.01 * mx) ds.push_back(depth[i]);
    if(ds.empty()) return;
    std::nth_element(ds.begin(),ds.begin() + (long)(ds.size() / 2),ds.end());
    double h = ds[ds.size() / 2];
    auto kernel = [&](double cell)
    {
        int rad = std::max(1,(int)(std::ceil(3.0 * h / std::fabs(cell))));
        std::vector<double> k((size_t)(2 * rad + 1));
        double s = 0.0;
        for(int j = -rad; j <= rad; j++) { k[(size_t)(j + rad)] = 1.0 / std::cosh(M_PI * j * std::fabs(cell) / (2.0 * h)); s += k[(size_t)(j + rad)]; }
        for(double & v : k) v /= s;
        return k;
    };
    // a kernel narrower than a cell changes nothing
    if(3.0 * h < 0.5 * std::min(std::fabs(g.dx),std::fabs(g.dy))) return;
    std::vector<double> kx = kernel(g.dx), ky = kernel(g.dy);
    int rx = (int)(kx.size() / 2), ry = (int)(ky.size() / 2);
    std::vector<double> tmp(n,0.0);
    #pragma omp parallel for
    for(int r = 0; r < g.nr; r++) for(int c = 0; c < g.nc; c++)
    {
        double s = 0.0;
        for(int j = -rx; j <= rx; j++)
        {
            int cc = std::clamp(c + j,0,g.nc - 1);
            s += kx[(size_t)(j + rx)] * dz[(size_t)(r) * g.nc + cc];
        }
        tmp[(size_t)(r) * g.nc + c] = s;
    }
    #pragma omp parallel for
    for(int r = 0; r < g.nr; r++) for(int c = 0; c < g.nc; c++)
    {
        size_t i = (size_t)(r) * g.nc + c;
        if(depth[i] <= 0.0) { eta[i] = dz[i]; continue; }
        double s = 0.0;
        for(int j = -ry; j <= ry; j++)
        {
            int rr = std::clamp(r + j,0,g.nr - 1);
            s += ky[(size_t)(j + ry)] * tmp[(size_t)(rr) * g.nc + c];
        }
        eta[i] = s;
    }
}

// the change of the surface by a crater: a parabolic cavity, the rim (a Gaussian ring) holding a share of its volume
inline void CraterDisplacement(const Crater & k, const Grid & g, std::vector<double> & eta)
{
    size_t n = (size_t)(g.nr) * g.nc;
    eta.assign(n,0.0);
    double cx, cy;
    g.to_grid(k.lon,k.lat,cx,cy);
    double R = std::max(1.0,k.radius), D = k.depth;
    // the volume of the cavity: pi R^2 D / 2; a ring of height A and width w at R holds about 2 pi R w sqrt(pi) A, which
    // is the share rim of the volume of the cavity
    double w = 0.25 * R;
    double vol = 0.5 * M_PI * R * R * D;
    double A = k.rim * vol / (2.0 * M_PI * R * w * std::sqrt(M_PI));
    for(int r = 0; r < g.nr; r++) for(int c = 0; c < g.nc; c++)
    {
        double d = std::hypot(g.X(c) - cx,g.Y(r) - cy);
        double v = d < R? -D * (1.0 - d * d / (R * R)) : 0.0;
        v += A * std::exp(-((d - R) / w) * ((d - R) / w));
        eta[(size_t)(r) * g.nc + c] = v;
    }
}

}

#endif
