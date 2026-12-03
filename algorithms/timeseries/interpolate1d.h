#ifndef FHTS_INTERPOLATE1D_H
#define FHTS_INTERPOLATE1D_H

/*
 * Values between the points of a series (x, y; x increasing after sorting): nearest, step (the value before), linear,
 * cubic (the natural cubic spline through all points), akima (a local spline: only the neighbouring points shape a
 * piece, no overshoot near outliers), pchip (a monotone cubic: no overshoot at all, keeps the series rising or falling)
 * and kriging (ordinary kriging with a fitted variogram, see kriging.h). Outside the range of x: the end values
 * (extrapolate: linear from the end pieces). Also the bicubic value of a grid at a fractional cell (Catmull-Rom).
 */

#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <numeric>
#include "kriging.h"

namespace fhts
{

struct Points1D
{
    std::vector<double> x, y;
};

// the points sorted by x, without missing values, the y of equal x averaged
inline Points1D SortedPoints(const std::vector<double> & x, const std::vector<double> & y)
{
    std::vector<size_t> idx;
    for(size_t i = 0; i < x.size() && i < y.size(); i++) if(std::isfinite(x[i]) && std::isfinite(y[i])) idx.push_back(i);
    std::stable_sort(idx.begin(),idx.end(),[&](size_t a, size_t b) { return x[a] < x[b]; });
    Points1D p;
    for(size_t k = 0; k < idx.size();)
    {
        size_t j = k;
        double s = 0.0;
        while(j < idx.size() && x[idx[j]] == x[idx[k]]) { s += y[idx[j]]; j++; }
        p.x.push_back(x[idx[k]]);
        p.y.push_back(s / (double)(j - k));
        k = j;
    }
    return p;
}

// the second derivatives of the natural cubic spline
inline std::vector<double> SplineSecond(const Points1D & p)
{
    size_t n = p.x.size();
    std::vector<double> m(n,0.0), u(n,0.0);
    for(size_t i = 1; i + 1 < n; i++)
    {
        double sig = (p.x[i] - p.x[i - 1]) / (p.x[i + 1] - p.x[i - 1]);
        double q = sig * m[i - 1] + 2.0;
        m[i] = (sig - 1.0) / q;
        double d = (p.y[i + 1] - p.y[i]) / (p.x[i + 1] - p.x[i]) - (p.y[i] - p.y[i - 1]) / (p.x[i] - p.x[i - 1]);
        u[i] = (6.0 * d / (p.x[i + 1] - p.x[i - 1]) - sig * u[i - 1]) / q;
    }
    for(size_t k = n - 1; k-- > 0;) m[k] = m[k] * m[k + 1] + u[k];
    if(n > 0) { m[0] = 0.0; m[n - 1] = 0.0; }
    return m;
}

// the slopes at the points of akima (local) or pchip (monotone, Fritsch-Carlson)
inline std::vector<double> LocalSlopes(const Points1D & p, bool monotone)
{
    size_t n = p.x.size();
    std::vector<double> d(n > 1? n - 1 : 0), s(n,0.0);
    for(size_t i = 0; i + 1 < n; i++) d[i] = (p.y[i + 1] - p.y[i]) / (p.x[i + 1] - p.x[i]);
    if(n < 2) return s;
    if(n == 2) { s[0] = s[1] = d[0]; return s; }
    if(monotone)
    {
        for(size_t i = 1; i + 1 < n; i++)
        {
            if(d[i - 1] * d[i] <= 0.0) { s[i] = 0.0; continue; }
            double h0 = p.x[i] - p.x[i - 1], h1 = p.x[i + 1] - p.x[i];
            double w1 = 2.0 * h1 + h0, w2 = h1 + 2.0 * h0;
            s[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i]);
        }
        auto end = [&](double h0, double h1, double d0, double d1)
        {
            double v = ((2.0 * h0 + h1) * d0 - h0 * d1) / (h0 + h1);
            if(v * d0 <= 0.0) return 0.0;
            if(d0 * d1 <= 0.0 && std::fabs(v) > std::fabs(3.0 * d0)) return 3.0 * d0;
            return v;
        };
        s[0] = end(p.x[1] - p.x[0],p.x[2] - p.x[1],d[0],d[1]);
        s[n - 1] = end(p.x[n - 1] - p.x[n - 2],p.x[n - 2] - p.x[n - 3],d[n - 2],d[n - 3]);
        return s;
    }
    //akima: the slopes weighted by the differences of the neighbouring slopes (two extra slopes at each end)
    std::vector<double> m(n + 3);
    for(size_t i = 0; i + 1 < n; i++) m[i + 2] = d[i];
    m[1] = 2.0 * m[2] - m[3]; m[0] = 2.0 * m[1] - m[2];
    m[n + 1] = 2.0 * m[n] - m[n - 1]; m[n + 2] = 2.0 * m[n + 1] - m[n];
    for(size_t i = 0; i < n; i++)
    {
        double w1 = std::fabs(m[i + 3] - m[i + 2]), w2 = std::fabs(m[i + 1] - m[i]);
        s[i] = (w1 + w2) < 1e-12? 0.5 * (m[i + 1] + m[i + 2]) : (w1 * m[i + 1] + w2 * m[i + 2]) / (w1 + w2);
    }
    return s;
}

// values at xi; method: nearest, step, linear, cubic, akima, pchip, kriging; extrapolate: beyond the ends linear, else the end value
inline std::vector<double> Interpolate1D(const std::vector<double> & x, const std::vector<double> & y, const std::vector<double> & xi,
                                         const std::string & method = "linear", bool extrapolate = false)
{
    if(method == "kriging") return Krige1D(x,y,xi);
    Points1D p = SortedPoints(x,y);
    size_t n = p.x.size();
    std::vector<double> out(xi.size(),std::nan(""));
    if(n == 0) return out;
    std::vector<double> m2, sl;
    if(method == "cubic" && n > 2) m2 = SplineSecond(p);
    if((method == "akima" || method == "pchip") && n > 1) sl = LocalSlopes(p,method == "pchip");
    for(size_t k = 0; k < xi.size(); k++)
    {
        double v = xi[k];
        if(!std::isfinite(v)) continue;
        if(n == 1) { out[k] = p.y[0]; continue; }
        if(v <= p.x[0] || v >= p.x[n - 1])
        {
            bool lo = v <= p.x[0];
            size_t a = lo? 0 : n - 2;
            if(extrapolate && method != "nearest" && method != "step")
            {
                double s = (p.y[a + 1] - p.y[a]) / (p.x[a + 1] - p.x[a]);
                out[k] = lo? p.y[0] + s * (v - p.x[0]) : p.y[n - 1] + s * (v - p.x[n - 1]);
            }else
            {
                out[k] = lo? p.y[0] : p.y[n - 1];
            }
            continue;
        }
        size_t i = (size_t)(std::upper_bound(p.x.begin(),p.x.end(),v) - p.x.begin()) - 1;
        double h = p.x[i + 1] - p.x[i], t = (v - p.x[i]) / h;
        if(method == "nearest") out[k] = t < 0.5? p.y[i] : p.y[i + 1];
        else if(method == "step") out[k] = p.y[i];
        else if(method == "cubic" && !m2.empty())
        {
            double a = 1.0 - t, b = t;
            out[k] = a * p.y[i] + b * p.y[i + 1] + ((a * a * a - a) * m2[i] + (b * b * b - b) * m2[i + 1]) * h * h / 6.0;
        }else if((method == "akima" || method == "pchip") && !sl.empty())
        {
            double t2 = t * t, t3 = t2 * t;
            out[k] = (2 * t3 - 3 * t2 + 1) * p.y[i] + (t3 - 2 * t2 + t) * h * sl[i] + (-2 * t3 + 3 * t2) * p.y[i + 1] + (t3 - t2) * h * sl[i + 1];
        }else
        {
            out[k] = p.y[i] + (p.y[i + 1] - p.y[i]) * t;
        }
    }
    return out;
}

inline const std::vector<std::string> & Methods1D() { static std::vector<std::string> v = {"linear","nearest","step","cubic","akima","pchip","kriging"}; return v; }

// the bicubic (Catmull-Rom) value of a grid at a fractional cell (r, c measured from the centre of the first cell);
// at(row, column) gives the value of a cell (NaN: missing); bilinear where a neighbour is missing
template<typename F>
inline double Bicubic(const F & cell, int rows, int cols, double r, double c)
{
    int r0 = (int)(std::floor(r)), c0 = (int)(std::floor(c));
    double fr = r - r0, fc = c - c0;
    auto at = [&](int rr, int cc) -> double
    {
        rr = std::clamp(rr,0,rows - 1); cc = std::clamp(cc,0,cols - 1);
        return cell(rr,cc);
    };
    auto cr = [](double p0, double p1, double p2, double p3, double t)
    {
        return p1 + 0.5 * t * (p2 - p0 + t * (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3 + t * (3.0 * (p1 - p2) + p3 - p0)));
    };
    double col[4];
    bool ok = true;
    for(int i = 0; i < 4 && ok; i++)
    {
        double v[4];
        for(int j = 0; j < 4; j++) { v[j] = at(r0 - 1 + i,c0 - 1 + j); if(!std::isfinite(v[j])) ok = false; }
        col[i] = cr(v[0],v[1],v[2],v[3],fc);
    }
    if(ok) return cr(col[0],col[1],col[2],col[3],fr);
    double a = at(r0,c0), b = at(r0,c0 + 1), d = at(r0 + 1,c0), e = at(r0 + 1,c0 + 1);
    return (1 - fr) * ((1 - fc) * a + fc * b) + fr * ((1 - fc) * d + fc * e);
}

}

#endif
