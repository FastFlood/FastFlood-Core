#ifndef FHTS_HYDROGRAPH_H
#define FHTS_HYDROGRAPH_H

/*
 * Hydrographs of a catchment from rain:
 *  - the effective rain (runoff) of the SCS curve number method (cumulative: Pe = (P - Ia)^2 / (P - Ia + S),
 *    S = 25400 / CN - 254 mm, Ia = 0.2 S) or of a constant loss rate and a runoff coefficient
 *  - unit hydrographs (m3/s for 1 mm of runoff over the catchment in one step): SCS curvilinear (the dimensionless
 *    table, tp = step / 2 + 0.6 tc), SCS triangular, Nash (a cascade of n linear reservoirs of k hours) and a linear
 *    reservoir; the discharge is the convolution of the effective rain with the unit hydrograph, plus base flow
 *  - the moving sums of a series (for intensity-duration-frequency curves: the largest sum over a duration per year)
 */

#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <numeric>

namespace fhts
{

// effective rain per step (mm) of the SCS curve number method
inline std::vector<double> RunoffCN(const std::vector<double> & rain_mm, double cn, double ia_ratio = 0.2)
{
    std::vector<double> out(rain_mm.size(),0.0);
    if(!(cn > 0)) return out;
    double S = 25400.0 / std::min(cn,99.9) - 254.0, Ia = ia_ratio * S, P = 0.0, prev = 0.0;
    for(size_t i = 0; i < rain_mm.size(); i++)
    {
        if(std::isfinite(rain_mm[i]) && rain_mm[i] > 0) P += rain_mm[i];
        double pe = P > Ia? (P - Ia) * (P - Ia) / (P - Ia + S) : 0.0;
        out[i] = pe - prev;
        prev = pe;
    }
    return out;
}

// effective rain per step of a constant loss (mm per hour) and a runoff coefficient
inline std::vector<double> RunoffLoss(const std::vector<double> & rain_mm, double step_h, double loss_mm_h, double coefficient = 1.0)
{
    std::vector<double> out(rain_mm.size(),0.0);
    for(size_t i = 0; i < rain_mm.size(); i++) if(std::isfinite(rain_mm[i])) out[i] = coefficient * std::max(0.0,rain_mm[i] - loss_mm_h * step_h);
    return out;
}

// the time of concentration (hours) of Kirpich: length in m, slope in m/m
inline double KirpichTc(double length_m, double slope) { return 0.0195 * std::pow(length_m,0.77) * std::pow(std::max(slope,1e-5),-0.385) / 60.0; }

// a unit hydrograph: discharge (m3/s) per step for 1 mm of runoff in one step over area_km2; method scs, triangular,
// nash (n reservoirs of k hours) or reservoir (k hours); tc: the time of concentration in hours (scs, triangular)
inline std::vector<double> UnitHydrograph(const std::string & method, double area_km2, double step_h, double tc_h, double k_h = 1.0, double n = 3.0)
{
    std::vector<double> u;
    double volume = area_km2 * 1e3;                // m3 of 1 mm over the area
    auto norm = [&](std::vector<double> & q)
    {
        double s = std::accumulate(q.begin(),q.end(),0.0) * step_h * 3600.0;
        if(s > 0) for(double & v : q) v *= volume / s;
    };
    if(method == "nash" || method == "reservoir")
    {
        if(method == "reservoir") n = 1.0;
        double k = std::max(k_h,1e-6);
        //(the mean of the impulse response over each step: Gamma(n, k) density integrated by sub steps)
        double end = k * (n + 10.0 * std::sqrt(n)) + step_h;
        for(double t0 = 0.0; t0 < end; t0 += step_h)
        {
            double s = 0;
            for(int j = 0; j < 20; j++)
            {
                double t = t0 + (j + 0.5) * step_h / 20.0;
                s += std::pow(t / k,n - 1.0) * std::exp(-t / k) / (k * std::tgamma(n));
            }
            u.push_back(s / 20.0);
        }
        norm(u);
        return u;
    }
    double tp = step_h / 2.0 + 0.6 * std::max(tc_h,step_h);
    if(method == "triangular")
    {
        double tb = 2.67 * tp;
        for(double t0 = 0.0; t0 < tb + step_h; t0 += step_h)
        {
            double s = 0;
            for(int j = 0; j < 20; j++)
            {
                double t = t0 + (j + 0.5) * step_h / 20.0;
                s += t <= tp? t / tp : (t < tb? (tb - t) / (tb - tp) : 0.0);
            }
            u.push_back(s / 20.0);
        }
        norm(u);
        return u;
    }
    //the SCS dimensionless unit hydrograph (t / tp, q / qp)
    static const double tt[] = {0,0.1,0.2,0.3,0.4,0.5,0.6,0.7,0.8,0.9,1.0,1.1,1.2,1.3,1.4,1.5,1.6,1.7,1.8,1.9,2.0,2.2,2.4,2.6,2.8,3.0,3.2,3.4,3.6,3.8,4.0,4.5,5.0};
    static const double qq[] = {0,0.03,0.1,0.19,0.31,0.47,0.66,0.82,0.93,0.99,1.0,0.99,0.93,0.86,0.78,0.68,0.56,0.46,0.39,0.33,0.28,0.207,0.147,0.107,0.077,0.055,0.04,0.029,0.021,0.015,0.011,0.005,0.0};
    const int N = (int)(sizeof(tt) / sizeof(tt[0]));
    auto f = [&](double r)
    {
        if(r <= 0 || r >= tt[N - 1]) return 0.0;
        int i = (int)(std::upper_bound(tt,tt + N,r) - tt) - 1;
        return qq[i] + (qq[i + 1] - qq[i]) * (r - tt[i]) / (tt[i + 1] - tt[i]);
    };
    for(double t0 = 0.0; t0 < 5.0 * tp + step_h; t0 += step_h)
    {
        double s = 0;
        for(int j = 0; j < 20; j++) s += f((t0 + (j + 0.5) * step_h / 20.0) / tp);
        u.push_back(s / 20.0);
    }
    norm(u);
    return u;
}

// the discharge of effective rain (mm per step) by a unit hydrograph, plus a base flow
inline std::vector<double> Convolve(const std::vector<double> & runoff_mm, const std::vector<double> & uh, double base = 0.0)
{
    std::vector<double> q(runoff_mm.size() + uh.size(),base);
    for(size_t i = 0; i < runoff_mm.size(); i++)
    {
        double r = runoff_mm[i];
        if(!(r > 0)) continue;
        for(size_t j = 0; j < uh.size(); j++) q[i + j] += r * uh[j];
    }
    while(q.size() > runoff_mm.size() && q.back() - base < 1e-9 * (1.0 + std::fabs(base))) q.pop_back();
    return q;
}

// the sums over windows of w steps (the window ending at each step; NaN until w steps are there or with a gap)
inline std::vector<double> MovingSum(const std::vector<double> & v, size_t w)
{
    std::vector<double> o(v.size(),std::nan(""));
    if(w == 0) return o;
    double s = 0;
    size_t bad = 0;
    for(size_t i = 0; i < v.size(); i++)
    {
        if(std::isfinite(v[i])) s += v[i]; else bad++;
        if(i >= w) { if(std::isfinite(v[i - w])) s -= v[i - w]; else bad--; }
        if(i + 1 >= w && bad == 0) o[i] = s;
    }
    return o;
}

}

#endif
