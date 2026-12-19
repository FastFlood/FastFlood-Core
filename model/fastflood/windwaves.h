#ifndef WINDWAVES_H
#define WINDWAVES_H

/*
 * Waves raised by the wind over the sea, for the coastal boundary of FastFlood (FastWave).
 *
 * The height and period of the waves grow with the wind speed, the distance over open water the wind blows over (the
 * fetch) and the depth of that water (Shore Protection Manual 1984, shallow water wave growth, with the wind stress
 * factor U_A = 0.71 U^1.23). The storm is taken to last long enough for the waves to reach the fetch-limited state.
 * Near the coast the waves break when they are higher than about 0.78 times the depth, and the broken waves raise the mean
 * level of the sea at the shore (wave setup, about 0.19 times the breaker height).
 *
 * The fetch is measured on a grid of the depth of the sea (positive, NaN or <= 0 on land) by walking upwind from a
 * point at sea along several rays spread over the direction sector of the wind (an effective fetch, as the mean of the
 * rays).
 */

#include <algorithm>
#include <cmath>
#include <vector>

namespace ffwave
{

constexpr double g = 9.81;
constexpr double breaker_index = 0.78;   // highest wave height over the depth before the wave breaks
constexpr double setup_factor = 0.19;    // the rise of the mean sea level at the shore over the breaker height

struct Waves
{
    double height_m = 0.0;   // significant wave height (Hs)
    double period_s = 0.0;   // peak period (Tp)
};

// the waves of a wind of wind_ms (10 m above the sea) over fetch_m of water with a mean depth of depth_m (depth_m <= 0:
// deep water), SPM 1984
inline Waves WindWaves(double wind_ms, double fetch_m, double depth_m)
{
    Waves w;
    if(!(wind_ms > 0.0) || !(fetch_m > 0.0)) return w;
    const double ua = 0.71 * std::pow(wind_ms,1.23);
    const double ua2 = ua * ua;
    const double f = g * fetch_m / ua2;
    if(depth_m > 0.0)
    {
        const double d = g * depth_m / ua2;
        const double th = std::tanh(0.530 * std::pow(d,0.75));
        const double tt = std::tanh(0.833 * std::pow(d,0.375));
        w.height_m = 0.283 * th * std::tanh(0.00565 * std::sqrt(f) / th) * ua2 / g;
        w.period_s = 7.54 * tt * std::tanh(0.0379 * std::pow(f,1.0 / 3.0) / tt) * ua / g;
    }else
    {
        // deep water: the fetch-limited growth up to the fully developed sea
        w.height_m = std::min(1.6e-3 * std::sqrt(f),0.243) * ua2 / g;
        w.period_s = std::min(2.857e-1 * std::pow(f,1.0 / 3.0),8.134) * ua / g;
    }
    return w;
}

// the highest wave that reaches water of depth_m without breaking
inline double BreakingHeight(double height_m, double depth_m)
{
    return depth_m > 0.0? std::min(height_m,breaker_index * depth_m) : height_m;
}

// the rise of the mean sea level at the shore by waves that break at height_m
inline double WaveSetup(double height_m)
{
    return setup_factor * std::max(0.0,height_m);
}

// a grid of the depth of the sea in a plane in meters (rows from north to south, cells of cell_m meters)
struct DepthGrid
{
    int nr = 0, nc = 0;
    double cell_m = 0.0;
    std::vector<float> depth;   // > 0: sea, else land or nothing

    bool Sea(int r, int c) const
    {
        if(r < 0 || c < 0 || r >= nr || c >= nc) return false;
        float d = depth[(size_t)(r) * nc + c];
        return std::isfinite(d) && d > 0.0f;
    }
    float At(int r, int c) const { return depth[(size_t)(r) * nc + c]; }
};

struct Fetch
{
    double fetch_m = 0.0;       // the effective fetch (mean over the rays)
    double depth_m = 0.0;       // the mean depth over the fetch
    bool open = false;          // a ray reached the edge of the grid: the fetch is at least this long
};

// the fetch of a wind that comes from from_deg (degrees from north, clockwise) to the sea cell (r,c): the mean length of
// rays at angles over +- spread_deg around it, upwind over the sea until land or the edge of the grid
inline Fetch FetchAt(const DepthGrid & g, int r, int c, double from_deg, double spread_deg = 15.0, int rays = 7)
{
    Fetch out;
    if(!g.Sea(r,c) || g.cell_m <= 0.0) return out;
    double sum_len = 0.0, sum_depth = 0.0, n_depth = 0.0;
    const double step = 0.5;   // cells
    const double pi = 3.14159265358979323846;
    for(int k = 0; k < rays; k++)
    {
        double a = from_deg + (rays > 1? spread_deg * (2.0 * k / (rays - 1) - 1.0) : 0.0);
        // upwind: towards where the wind comes from (north is up, row 0)
        double dx = std::sin(a * pi / 180.0), dy = -std::cos(a * pi / 180.0);
        double x = c + 0.5, y = r + 0.5, len = 0.0;
        for(;;)
        {
            x += dx * step;
            y += dy * step;
            int cc = (int)(std::floor(x)), rr = (int)(std::floor(y));
            if(rr < 0 || cc < 0 || rr >= g.nr || cc >= g.nc) { out.open = true; break; }
            if(!g.Sea(rr,cc)) break;
            len += step;
            sum_depth += g.At(rr,cc);
            n_depth += 1.0;
        }
        sum_len += len * g.cell_m;
    }
    out.fetch_m = sum_len / rays;
    out.depth_m = n_depth > 0.0? sum_depth / n_depth : (double)(g.At(r,c));
    return out;
}

// the sea cell nearest to (r,c) (itself when it is sea), false when the grid has no sea
inline bool NearestSea(const DepthGrid & g, int & r, int & c)
{
    if(g.Sea(r,c)) return true;
    double best = 1e300;
    int br = -1, bc = -1;
    for(int i = 0; i < g.nr; i++) for(int j = 0; j < g.nc; j++)
    {
        if(!g.Sea(i,j)) continue;
        double d = (double)(i - r) * (i - r) + (double)(j - c) * (j - c);
        if(d < best) { best = d; br = i; bc = j; }
    }
    if(br < 0) return false;
    r = br;
    c = bc;
    return true;
}

} // namespace ffwave

#endif // WINDWAVES_H
