#ifndef DEMCOREGISTER_H
#define DEMCOREGISTER_H

/*
 * Co-registration of two elevation models of the same place (Nuth and Kaab 2011): a shift of the second model shows in
 * the differences on slopes, dh = tan(slope) (north cos(aspect) + east sin(aspect)) + up. The fit of that curve over the
 * stable terrain gives the shift, the second model is moved by it and the fit repeated until the shift is small; the
 * vertical shift is the median of the differences that are left. Without stable areas given all cells are used, with
 * the outliers (more than 3 NMAD from the median) and the flat and the very steep cells left out.
 */

#include <vector>
#include <cmath>
#include <algorithm>
#include <functional>

struct DEMGrid
{
    int rows = 0, cols = 0;
    double dx = 1.0, dy = 1.0;               // cell sizes in meters (positive), rows go south
    std::vector<float> z;                    // NaN: missing
    float at(int r, int c) const { return z[(size_t)(r) * cols + c]; }
};

struct DEMCoregisterResult
{
    double east = 0.0, north = 0.0, up = 0.0;   // the shift of the second model (m): move it by minus this
    int iterations = 0;
    double nmad_before = 0.0, nmad_after = 0.0;   // the spread of the differences on the stable terrain (m)
    size_t samples = 0;
    std::vector<float> aligned;                   // the second model, moved onto the first
};

namespace demcoreg_detail
{

// bilinear value at a fractional cell (NaN outside or next to missing cells)
inline float Sample(const DEMGrid & g, double r, double c)
{
    int r0 = (int)(std::floor(r)), c0 = (int)(std::floor(c));
    if(r0 < 0 || c0 < 0 || r0 + 1 >= g.rows || c0 + 1 >= g.cols)
    {
        int rr = (int)(std::lround(r)), cc = (int)(std::lround(c));
        if(rr < 0 || cc < 0 || rr >= g.rows || cc >= g.cols) return std::nanf("");
        return g.at(rr,cc);
    }
    double fr = r - r0, fc = c - c0;
    float a = g.at(r0,c0), b = g.at(r0,c0 + 1), d = g.at(r0 + 1,c0), e = g.at(r0 + 1,c0 + 1);
    if(std::isnan(a) || std::isnan(b) || std::isnan(d) || std::isnan(e)) return std::nanf("");
    return (float)((1.0 - fr) * ((1.0 - fc) * a + fc * b) + fr * ((1.0 - fc) * d + fc * e));
}

// the second model moved by (east, north) meters: the value at x is the value of the second model at x + shift
inline std::vector<float> Shifted(const DEMGrid & g, double east, double north)
{
    std::vector<float> o(g.z.size());
    double dc = east / g.dx, dr = -north / g.dy;
    #pragma omp parallel for
    for(int r = 0; r < g.rows; r++) for(int c = 0; c < g.cols; c++) o[(size_t)(r) * g.cols + c] = Sample(g,r + dr,c + dc);
    return o;
}

inline double Median(std::vector<double> v)
{
    if(v.empty()) return 0.0;
    size_t m = v.size() / 2;
    std::nth_element(v.begin(),v.begin() + m,v.end());
    return v[m];
}

inline double NMAD(const std::vector<double> & v, double med)
{
    std::vector<double> d(v.size());
    for(size_t i = 0; i < v.size(); i++) d[i] = std::fabs(v[i] - med);
    return 1.4826 * Median(d);
}

// solves the 3 x 3 system m x = b (false: singular)
inline bool Solve3(double m[3][3], double b[3], double x[3])
{
    double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    if(std::fabs(det) < 1e-12) return false;
    for(int k = 0; k < 3; k++)
    {
        double t[3][3];
        for(int i = 0; i < 3; i++) for(int j = 0; j < 3; j++) t[i][j] = j == k? b[i] : m[i][j];
        x[k] = (t[0][0] * (t[1][1] * t[2][2] - t[1][2] * t[2][1]) - t[0][1] * (t[1][0] * t[2][2] - t[1][2] * t[2][0]) + t[0][2] * (t[1][0] * t[2][1] - t[1][1] * t[2][0])) / det;
    }
    return true;
}

}

// the shift of moving onto reference (same grid; stable: 1 for the cells of stable terrain, empty: all cells)
inline DEMCoregisterResult DEMCoregister(const DEMGrid & reference, const DEMGrid & moving, const std::vector<char> & stable, int max_iter = 10,
                                         double min_slope_deg = 3.0, double max_slope_deg = 70.0, const std::function<bool(int)> & tick = nullptr)
{
    using namespace demcoreg_detail;
    DEMCoregisterResult res;
    const int R = reference.rows, C = reference.cols;
    //slope and aspect of the reference (aspect: the direction downhill, clockwise from north)
    std::vector<float> tans((size_t)(R) * C,std::nanf("")), asp((size_t)(R) * C,std::nanf(""));
    const double t0 = std::tan(min_slope_deg * 3.14159265358979 / 180.0), t1 = std::tan(max_slope_deg * 3.14159265358979 / 180.0);
    for(int r = 1; r + 1 < R; r++) for(int c = 1; c + 1 < C; c++)
    {
        float zw = reference.at(r,c - 1), ze = reference.at(r,c + 1), zn = reference.at(r - 1,c), zs = reference.at(r + 1,c);
        if(std::isnan(zw) || std::isnan(ze) || std::isnan(zn) || std::isnan(zs)) continue;
        double ge = (ze - zw) / (2.0 * reference.dx), gn = (zn - zs) / (2.0 * reference.dy);
        double t = std::sqrt(ge * ge + gn * gn);
        if(t < t0 || t > t1) continue;
        tans[(size_t)(r) * C + c] = (float)(t);
        asp[(size_t)(r) * C + c] = (float)(std::atan2(-ge,-gn));
    }
    //(at most about a million samples)
    size_t N = (size_t)(R) * C;
    size_t stride = std::max<size_t>(1,N / 1000000);
    auto differences = [&](const std::vector<float> & m, std::vector<double> & dh, std::vector<size_t> & idx)
    {
        dh.clear(); idx.clear();
        for(size_t i = 0; i < N; i += stride)
        {
            if(!stable.empty() && !stable[i]) continue;
            float a = reference.z[i], b = m[i];
            if(std::isnan(a) || std::isnan(b)) continue;
            dh.push_back((double)(b) - a);
            idx.push_back(i);
        }
    };
    std::vector<float> cur = moving.z;
    std::vector<double> dh;
    std::vector<size_t> idx;
    differences(cur,dh,idx);
    if(dh.size() < 10)
    {
        res.aligned = cur;
        return res;
    }
    res.nmad_before = NMAD(dh,Median(dh));
    double se = 0.0, sn = 0.0;
    for(int it = 0; it < max_iter; it++)
    {
        if(tick && !tick(it)) break;
        double med = Median(dh), nm = NMAD(dh,med);
        double m[3][3] = {{0,0,0},{0,0,0},{0,0,0}}, b[3] = {0,0,0};
        size_t n = 0;
        for(size_t k = 0; k < dh.size(); k++)
        {
            size_t i = idx[k];
            if(std::isnan(tans[i]) || std::fabs(dh[k] - med) > 3.0 * std::max(nm,1e-6)) continue;
            //(the curve multiplied by tan(slope): the vertical shift is then a constant, not a term of 1 / tan(slope))
            double y = dh[k];
            double f[3] = {tans[i] * std::cos((double)(asp[i])),tans[i] * std::sin((double)(asp[i])),1.0};
            for(int a = 0; a < 3; a++) { b[a] += f[a] * y; for(int q = 0; q < 3; q++) m[a][q] += f[a] * f[q]; }
            n++;
        }
        double x[3];
        if(n < 10 || !Solve3(m,b,x)) break;
        se += x[1]; sn += x[0];
        res.iterations = it + 1;
        cur = Shifted(moving,se,sn);
        differences(cur,dh,idx);
        if(dh.size() < 10) break;
        if(std::sqrt(x[0] * x[0] + x[1] * x[1]) < 0.01 * std::min(reference.dx,reference.dy)) break;
    }
    double up = Median(dh);
    res.east = se;
    res.north = sn;
    res.up = up;
    for(float & v : cur) if(!std::isnan(v)) v -= (float)(up);
    for(double & v : dh) v -= up;
    res.nmad_after = NMAD(dh,0.0);
    res.samples = dh.size();
    res.aligned = std::move(cur);
    return res;
}

#endif
