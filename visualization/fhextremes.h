#ifndef FHEXTREMES_H
#define FHEXTREMES_H

/*
 * Extremes of series with the distributions of fhdistributions.h (fitted by L-moments where they can be):
 *  - peaks over a threshold (declustered: the largest value of a run above it, runs closer than a separation are one)
 *    with the generalized Pareto distribution of the peaks and their yearly rate (Poisson): the level of a return
 *    period T is the quantile 1 - 1 / (rate T) of the peaks
 *  - the metastatistical extreme value distribution (MEV, Marani and Ignaccolo 2015): a Weibull distribution of the
 *    ordinary events of every year, F(x) = mean over the years of F_year(x)^n_year; uses all events, not only the
 *    maxima, so it is steadier for short records
 *  - intensity-duration-frequency from a series: the largest sum over each duration per year, a distribution of
 *    the extremes per duration, the intensities of return periods (and Sherman curves i = a / (d + b)^n)
 *  - the parameters of a distribution per cell of maps of yearly maxima
 */

#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <sstream>
#include <map>
#include "fhdistributions.h"
#include "../algorithms/timeseries/timeseries.h"
#include "../algorithms/timeseries/hydrograph.h"

namespace fhext
{

// the peaks of runs above a threshold; runs separated by fewer than separation steps below it are one
inline std::vector<double> Peaks(const std::vector<double> & v, double threshold, int separation, std::vector<size_t> * where = nullptr)
{
    std::vector<double> p;
    if(where) where->clear();
    double best = -INFINITY;
    size_t at = 0, last_above = 0;
    bool in = false;
    for(size_t i = 0; i < v.size(); i++)
    {
        if(!std::isfinite(v[i])) continue;
        if(v[i] > threshold)
        {
            if(in && i - last_above > (size_t)(std::max(1,separation))) { p.push_back(best); if(where) where->push_back(at); best = -INFINITY; }
            in = true;
            last_above = i;
            if(v[i] > best) { best = v[i]; at = i; }
        }
    }
    if(in) { p.push_back(best); if(where) where->push_back(at); }
    return p;
}

// the return levels of peaks over a threshold in years of record; err when it can not
inline std::vector<double> POTLevels(const std::vector<double> & v, double years, double threshold, int separation, const std::vector<double> & T, std::string & err, fhdist::Dist * fitted = nullptr, double * rate = nullptr)
{
    std::vector<double> peaks = Peaks(v,threshold,separation), out;
    if(peaks.size() < 5) { err = "Fewer than 5 peaks above the threshold"; return out; }
    if(!(years > 0)) { err = "The years of the record are needed"; return out; }
    std::vector<double> ex;
    for(double p : peaks) ex.push_back(p - threshold);
    fhdist::Dist d = fhdist::Fit("gpd",ex,err);
    if(!d.ok) return out;
    double lambda = (double)(peaks.size()) / years;
    for(double t : T) out.push_back(lambda * t > 1.0? threshold + fhdist::Quantile(d,1.0 - 1.0 / (lambda * t)) : NAN);
    if(fitted) *fitted = d;
    if(rate) *rate = lambda;
    return out;
}

// MEV: times in seconds; the ordinary events: values above the threshold (declustered with separation); per year a
// Weibull distribution (L-moments of the events), the return levels by bisection of the mixture
inline std::vector<double> MEVLevels(const std::vector<double> & t, const std::vector<double> & v, double threshold, int separation, const std::vector<double> & T, std::string & err, std::string * info = nullptr)
{
    std::vector<double> out;
    std::vector<size_t> at;
    std::vector<double> peaks = Peaks(v,threshold,separation,&at);
    std::map<int,std::vector<double>> years;
    for(size_t k = 0; k < peaks.size(); k++) years[fhts::YearOf(t[at[k]])].push_back(peaks[k] - threshold);
    //(years without events count too: F_year = 1)
    std::map<int,bool> all;
    for(size_t i = 0; i < t.size(); i++) if(std::isfinite(t[i]) && i < v.size() && std::isfinite(v[i])) all[fhts::YearOf(t[i])] = true;
    std::vector<fhdist::Dist> w;
    std::vector<double> n;
    size_t empty = 0;
    for(const auto & y : all)
    {
        auto it = years.find(y.first);
        if(it == years.end() || it->second.size() < 3) { empty++; continue; }
        std::string e;
        fhdist::Dist d = fhdist::Fit("weibull",it->second,e);
        if(!d.ok) continue;
        w.push_back(d);
        n.push_back((double)(it->second.size()));
    }
    if(w.size() < 3) { err = "Fewer than 3 years with 3 events above the threshold"; return out; }
    double ny = (double)(w.size() + empty);
    auto F = [&](double x)
    {
        double s = (double)(empty);
        for(size_t k = 0; k < w.size(); k++) s += std::pow(fhdist::Cdf(w[k],x),n[k]);
        return s / ny;
    };
    double hi = 1.0;
    for(const auto & y : years) for(double a : y.second) hi = std::max(hi,a);
    for(double tt : T)
    {
        if(!(tt > 1)) { out.push_back(NAN); continue; }
        double p = 1.0 - 1.0 / tt, a = 0.0, b = hi;
        int guard = 0;
        while(F(b) < p && guard++ < 60) b *= 2.0;
        for(int k = 0; k < 100; k++) { double m = 0.5 * (a + b); if(F(m) < p) a = m; else b = m; }
        out.push_back(threshold + 0.5 * (a + b));
    }
    if(info) *info = std::to_string(w.size()) + " years with events, " + std::to_string(empty) + " without, " + std::to_string(peaks.size()) + " events";
    return out;
}

struct IDF
{
    std::vector<double> durations, periods;    // hours, years
    std::vector<std::vector<double>> intensity; // [duration][period] mm/h
    std::vector<std::vector<double>> maxima;    // [duration][year] mm/h
    std::vector<double> years;
    std::string dist;
};

// IDF from a series of rain depths (mm per step) with times in seconds
inline IDF IDFOf(const std::vector<double> & t, const std::vector<double> & rain, const std::vector<double> & durations_h, const std::vector<double> & T, const std::string & dist, std::string & err)
{
    IDF r;
    r.periods = T; r.dist = dist;
    double step = fhts::TimeStep(t);
    if(!(step > 0)) { err = "No time step in the times"; return r; }
    for(double d : durations_h)
    {
        size_t w = (size_t)(std::llround(d * 3600.0 / step));
        if(w < 1) continue;
        std::vector<double> s = fhts::MovingSum(rain,w), ys, mx;
        fhts::AnnualMaxima(t,s,ys,mx,0.5);
        if(mx.size() < 3) { err = "Fewer than 3 years (with at least half of the steps) for a duration of " + std::to_string(d) + " h"; return r; }
        for(double & m : mx) m /= (double)(w) * step / 3600.0;
        fhdist::Dist f = fhdist::Fit(dist,mx,err);
        if(!f.ok) return r;
        std::vector<double> in;
        for(double tt : T) in.push_back(fhdist::ReturnLevel(f,tt));
        r.durations.push_back((double)(w) * step / 3600.0);
        r.intensity.push_back(in);
        r.maxima.push_back(mx);
        r.years = ys;
    }
    if(r.durations.empty()) err = "No duration of at least one step";
    return r;
}

}

#endif // FHEXTREMES_H
