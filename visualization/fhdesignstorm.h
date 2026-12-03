#ifndef FHDESIGNSTORM_H
#define FHDESIGNSTORM_H

/*
 * Design storms (Chicago, Keifer and Chu 1957) from the rainfall statistics of a place, as the website:
 *  - the IDF curves of the place (intensity per duration and return period), made consistent (the intensity falls with
 *    the duration and grows with the return period)
 *  - the Sherman equation i(t) = a / (t + b)^n fitted to the curve of a return period (a grid search over b with a
 *    linear fit of log i, then a Nelder-Mead refinement)
 *  - the Chicago hyetograph: before the peak i = a((1-n) t1 + b) / (t1 + b)^(1+n) with t1 = (tp - t) / r, after the
 *    peak the same with t2 = (t - tp) / (1 - r); r: the position of the peak in the storm
 * The DesignStorm tool (and script function) gives the hyetograph as a CSV table; the Climate drawer (Rain) shows it.
 */

#include <string>
#include <vector>
#include <numeric>
#include <map>
#include <cmath>
#include <sstream>
#include <algorithm>
#include <array>
#include "fhchartdata.h"
#include "fhclimate.h"
#include "../common/registry/toolregistry.h"

struct FHSherman
{
    double a = 10.0, b = 0.5, n = 0.5, r2 = 0.0, sse = 0.0;
};

// i(t) = a / (t + b)^n to durations (hours) and intensities (mm/h)
inline FHSherman FHFitSherman(const std::vector<double> & d, const std::vector<double> & in)
{
    FHSherman best;
    size_t N = d.size();
    if(N < 3) return best;
    double mean = 0.0;
    for(double v : in) mean += v;
    mean /= (double)(N);
    double sst = 0.0;
    for(double v : in) sst += (v - mean) * (v - mean);
    double bsse = 1e300;
    for(double b = 0.0; b <= 10.0 + 1e-9; b += 0.05)
    {
        double sx = 0, sy = 0, sxy = 0, sxx = 0;
        for(size_t k = 0; k < N; k++)
        {
            double x = std::log(d[k] + b), y = std::log(std::max(in[k],0.001));
            sx += x; sy += y; sxy += x * y; sxx += x * x;
        }
        double mx = sx / N, my = sy / N;
        double den = sxx - N * mx * mx;
        if(std::fabs(den) < 1e-10) continue;
        double slope = (sxy - N * mx * my) / den;
        double nn = -slope;
        if(nn <= 0.02 || nn >= 0.98) continue;
        double aa = std::exp(my - slope * mx);
        double sse = 0;
        for(size_t k = 0; k < N; k++) { double p = aa / std::pow(d[k] + b,nn); sse += (p - in[k]) * (p - in[k]); }
        if(sse < bsse) { bsse = sse; best.a = aa; best.b = b; best.n = nn; }
    }
    auto cost = [&](const std::array<double,3> & p)
    {
        if(p[0] <= 0 || p[1] < 0 || p[2] <= 0.01 || p[2] >= 0.99) return 1e12;
        double e = 0;
        for(size_t k = 0; k < N; k++) { double q = p[0] / std::pow(d[k] + p[1],p[2]); e += (q - in[k]) * (q - in[k]); }
        return e;
    };
    std::array<std::array<double,3>,4> sp = {{{best.a,best.b,best.n},{best.a * 1.05,best.b,best.n},{best.a,best.b + 0.1,best.n},{best.a,best.b,best.n * 1.05}}};
    std::array<double,4> fv;
    for(int i = 0; i < 4; i++) fv[(size_t)(i)] = cost(sp[(size_t)(i)]);
    for(int it = 0; it < 200; it++)
    {
        std::array<int,4> idx = {0,1,2,3};
        std::sort(idx.begin(),idx.end(),[&fv](int x, int y){ return fv[(size_t)(x)] < fv[(size_t)(y)]; });
        std::array<std::array<double,3>,4> s2;
        std::array<double,4> f2;
        for(int i = 0; i < 4; i++) { s2[(size_t)(i)] = sp[(size_t)(idx[(size_t)(i)])]; f2[(size_t)(i)] = fv[(size_t)(idx[(size_t)(i)])]; }
        sp = s2; fv = f2;
        std::array<double,3> c = {0,0,0};
        for(int i = 0; i < 3; i++) for(int k = 0; k < 3; k++) c[(size_t)(k)] += sp[(size_t)(i)][(size_t)(k)] / 3.0;
        auto at = [&](double t){ std::array<double,3> p; for(int k = 0; k < 3; k++) p[(size_t)(k)] = c[(size_t)(k)] + t * (sp[3][(size_t)(k)] - c[(size_t)(k)]); return p; };
        std::array<double,3> xr = at(-1.0);
        double fr = cost(xr);
        if(fr < fv[0])
        {
            std::array<double,3> xe = at(-2.0);
            double fe = cost(xe);
            if(fe < fr) { sp[3] = xe; fv[3] = fe; } else { sp[3] = xr; fv[3] = fr; }
        }else if(fr < fv[2]) { sp[3] = xr; fv[3] = fr; }
        else
        {
            std::array<double,3> xc = at(0.5);
            double fc = cost(xc);
            if(fc < fv[3]) { sp[3] = xc; fv[3] = fc; }
            else for(int i = 1; i < 4; i++) { for(int k = 0; k < 3; k++) sp[(size_t)(i)][(size_t)(k)] = sp[0][(size_t)(k)] + 0.5 * (sp[(size_t)(i)][(size_t)(k)] - sp[0][(size_t)(k)]); fv[(size_t)(i)] = cost(sp[(size_t)(i)]); }
        }
    }
    size_t bi = (size_t)(std::min_element(fv.begin(),fv.end()) - fv.begin());
    best.a = sp[bi][0]; best.b = sp[bi][1]; best.n = sp[bi][2]; best.sse = fv[bi];
    best.r2 = sst > 0? std::max(0.0,1.0 - best.sse / sst) : 1.0;
    return best;
}

struct FHHyetoStep
{
    double t_min = 0;          // the end of the step (minutes)
    double intensity = 0;      // mm/h
    double depth = 0;          // mm in the step
    double cum = 0;            // mm since the start
};

struct FHDesignStorm
{
    FHSherman sherman;
    std::vector<FHHyetoStep> steps;
    double peak = 0.0, total = 0.0, rp = 0.0, hours = 0.0, step_min = 0.0, peak_ratio = 0.5;
};

inline FHDesignStorm FHChicagoStorm(const FHSherman & s, double hours, double step_min, double r)
{
    FHDesignStorm d;
    d.sherman = s;
    d.hours = hours;
    d.step_min = step_min;
    d.peak_ratio = r = std::clamp(r,0.01,0.99);
    double dt = step_min / 60.0;
    int n = std::max(1,(int)(std::lround(hours / dt)));
    double tp = r * hours;
    double cum = 0;
    for(int m = 0; m < n; m++)
    {
        double t = (m + 0.5) * dt;
        double i = 0;
        if(t <= tp) { double t1 = (tp - t) / r; i = s.a * ((1 - s.n) * t1 + s.b) / std::pow(t1 + s.b,1 + s.n); }
        else { double t2 = (t - tp) / (1 - r); i = s.a * ((1 - s.n) * t2 + s.b) / std::pow(t2 + s.b,1 + s.n); }
        i = std::max(0.0,i);
        FHHyetoStep st;
        st.t_min = (m + 1) * step_min;
        st.intensity = i;
        st.depth = i * dt;
        cum += st.depth;
        st.cum = cum;
        d.peak = std::max(d.peak,i);
        d.steps.push_back(st);
    }
    d.total = cum;
    return d;
}

// the IDF curves of a chart of the climate drawer (rain): per return period the durations (h) and intensities (mm/h),
// made consistent as on the website
inline std::map<double,std::pair<std::vector<double>,std::vector<double>>> FHIdfFromChart(const FHChart & ch)
{
    std::map<double,std::pair<std::vector<double>,std::vector<double>>> out;
    std::vector<double> rps;
    std::vector<std::vector<double>> I;
    std::vector<double> dur;
    for(const FHChartSeries & s : ch.series)
    {
        double rp = std::atof(s.name.c_str());
        if(rp <= 0 || s.x.size() < 3) continue;
        rps.push_back(rp);
        std::vector<double> y = s.y;
        std::sort(y.begin(),y.end(),std::greater<double>());
        I.push_back(y);
        dur = s.x;
    }
    //(per duration, a longer return period has a larger intensity; the curves can come in any order)
    std::vector<size_t> order(rps.size());
    std::iota(order.begin(),order.end(),0);
    std::sort(order.begin(),order.end(),[&](size_t a, size_t b) { return rps[a] < rps[b]; });
    for(size_t j = 0; j < dur.size(); j++)
    {
        std::vector<double> v;
        for(auto & row : I) if(j < row.size()) v.push_back(row[j]);
        if(v.size() != I.size()) continue;
        std::sort(v.begin(),v.end());
        for(size_t i = 0; i < order.size(); i++) I[order[i]][j] = v[i];
    }
    for(size_t i = 0; i < rps.size(); i++) out[rps[i]] = {dur,I[i]};
    return out;
}

inline std::string FHDesignStormCsv(const FHDesignStorm & d)
{
    std::ostringstream o;
    o.setf(std::ios::fixed);
    o.precision(3);
    o << "# Chicago design storm: return period " << d.rp << " years, " << d.hours << " hours, steps of " << d.step_min << " minutes, peak at " << d.peak_ratio << "\n";
    o << "# Sherman i(t) = a / (t + b)^n: a = " << d.sherman.a << ", b = " << d.sherman.b << ", n = " << d.sherman.n << " (R2 " << d.sherman.r2 << ")\n";
    o << "# total " << d.total << " mm, peak " << d.peak << " mm/h\n";
    o << "time_min,intensity_mmh,depth_mm,cumulative_mm\n";
    for(const FHHyetoStep & s : d.steps) o << s.t_min << "," << s.intensity << "," << s.depth << "," << s.cum << "\n";
    return o.str();
}

inline FHChart FHDesignStormChart(const FHDesignStorm & d)
{
    FHChart c;
    c.title = "Chicago design storm";
    c.xlabel = "Time (minutes)";
    c.ylabel = "Intensity (mm/h)";
    c.y2label = "Cumulative (mm)";
    std::vector<double> t, i, cum;
    for(const FHHyetoStep & s : d.steps) { t.push_back(s.t_min - 0.5 * d.step_min); i.push_back(s.intensity); cum.push_back(s.cum); }
    c.Add("Intensity",t,i,FHChartKind::Bars);
    FHChartSeries & s = c.Add("Cumulative",t,cum,FHChartKind::Line);
    s.y2 = true;
    return c;
}

// (defined in fhdesignstorm.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterDesignStormTool();

#endif // FHDESIGNSTORM_H
