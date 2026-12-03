#ifndef FHTS_TIMESERIES_H
#define FHTS_TIMESERIES_H

/*
 * Time series:
 *  - times: dates and times as text (2024-03-01, 2024-03-01 12:30, 2024-03-01T12:30:00) or numbers, to seconds and back
 *  - quality: flags of suspicious values (missing codes such as -9999, out of a range, spikes by a Hampel filter: far
 *    from the median of a moving window in multiples of the median absolute deviation, steps larger than a limit,
 *    a value stuck for many steps) and their replacement (a value, NaN, or interpolated)
 *  - correlation of lags (cross and auto correlation)
 *  - forecasts with an uncertainty band: Holt-Winters (exponential smoothing, damped trend, additive season),
 *    seasonal autoregression (AR on the values without the season, the order by AIC), analogues (the k most similar
 *    recent windows and what followed them: purely from the data) and the ensemble of the three; the band from
 *    simulated futures with resampled errors
 *  - synthetic series of any length: without the linear trend, the distribution of the values per phase of the season
 *    (quantile mapping, so zeros and skew are kept) and an autoregression of their normal scores (the persistence)
 *  - a stochastic generator of rain at a station: wet or dry by a Markov chain of the first order per month (or per
 *    season of the given period), the amounts by a gamma distribution per month; for any period, at the resolution of
 *    the data, coarser (sums), or finer (a random cascade that splits every wet step)
 */

#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <numeric>
#include <random>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace fhts
{

inline double NaN() { return std::numeric_limits<double>::quiet_NaN(); }

// ---------------------------------------------------------------------------------------------------------------
// times

// days since 1970-01-01 of a date of the proleptic Gregorian calendar
inline long long DaysFromCivil(int y, int m, int d)
{
    y -= m <= 2;
    long long era = (y >= 0? y : y - 399) / 400;
    long long yoe = y - era * 400;
    long long doy = (153 * (m + (m > 2? -3 : 9)) + 2) / 5 + d - 1;
    long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
inline void CivilFromDays(long long z, int & y, int & m, int & d)
{
    z += 719468;
    long long era = (z >= 0? z : z - 146096) / 146097;
    long long doe = z - era * 146097;
    long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long long yy = yoe + era * 400;
    long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long long mp = (5 * doy + 2) / 153;
    d = (int)(doy - (153 * mp + 2) / 5 + 1);
    m = (int)(mp < 10? mp + 3 : mp - 9);
    y = (int)(yy + (m <= 2));
}

// seconds since 1970 of a date (and time) as text; a plain number is taken as it is (is_date false); NaN: not a time
inline double ParseTime(const std::string & t, bool * is_date = nullptr)
{
    if(is_date) *is_date = false;
    size_t a = t.find_first_not_of(" \t\"'"), b = t.find_last_not_of(" \t\r\n\"'");
    if(a == std::string::npos) return NaN();
    std::string s = t.substr(a,b - a + 1);
    int y = 0, mo = 0, d = 0, h = 0, mi = 0;
    double sec = 0.0;
    char sep = 0;
    int n = std::sscanf(s.c_str(),"%d-%d-%d%c%d:%d:%lf",&y,&mo,&d,&sep,&h,&mi,&sec);
    if(n < 3) n = std::sscanf(s.c_str(),"%d/%d/%d%c%d:%d:%lf",&y,&mo,&d,&sep,&h,&mi,&sec);
    if(n >= 3 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31 && y > 31)
    {
        if(is_date) *is_date = true;
        if(n < 5) { h = 0; mi = 0; }
        if(n < 7) sec = 0.0;
        return (double)(DaysFromCivil(y,mo,d)) * 86400.0 + h * 3600.0 + mi * 60.0 + sec;
    }
    char * end = nullptr;
    double v = std::strtod(s.c_str(),&end);
    if(end != s.c_str() && *end == 0) return v;
    return NaN();
}

// a time as text (the date alone at midnight when with_time is false)
inline std::string FormatTime(double seconds, bool with_time = true)
{
    long long z = (long long)(std::floor(seconds / 86400.0));
    int y, m, d;
    CivilFromDays(z,y,m,d);
    long long r = (long long)(std::llround(seconds - z * 86400.0));
    char buf[64];
    if(with_time) std::snprintf(buf,sizeof(buf),"%04d-%02d-%02d %02d:%02d:%02d",y,m,d,(int)(r / 3600),(int)(r / 60 % 60),(int)(r % 60));
    else std::snprintf(buf,sizeof(buf),"%04d-%02d-%02d",y,m,d);
    return buf;
}

// the month (1 to 12) and year of a time in seconds
inline int MonthOf(double seconds) { int y, m, d; CivilFromDays((long long)(std::floor(seconds / 86400.0)),y,m,d); return m; }
inline int YearOf(double seconds) { int y, m, d; CivilFromDays((long long)(std::floor(seconds / 86400.0)),y,m,d); return y; }

// the usual step of times (the median difference)
inline double TimeStep(const std::vector<double> & t)
{
    std::vector<double> d;
    for(size_t i = 1; i < t.size(); i++) if(std::isfinite(t[i]) && std::isfinite(t[i - 1]) && t[i] > t[i - 1]) d.push_back(t[i] - t[i - 1]);
    if(d.empty()) return NaN();
    std::nth_element(d.begin(),d.begin() + (long)(d.size() / 2),d.end());
    return d[d.size() / 2];
}

// the yearly maxima of a series with times in seconds (years with fewer than min_fraction of the usual steps are
// left out); years and maxima
inline void AnnualMaxima(const std::vector<double> & t, const std::vector<double> & v, std::vector<double> & years, std::vector<double> & maxima, double min_fraction = 0.0)
{
    years.clear(); maxima.clear();
    double step = TimeStep(t);
    std::vector<std::pair<int,double>> yv;
    for(size_t i = 0; i < t.size() && i < v.size(); i++) if(std::isfinite(t[i]) && std::isfinite(v[i])) yv.push_back({YearOf(t[i]),v[i]});
    std::stable_sort(yv.begin(),yv.end(),[](const std::pair<int,double> & a, const std::pair<int,double> & b) { return a.first < b.first; });
    for(size_t k = 0; k < yv.size();)
    {
        size_t j = k;
        double mx = -INFINITY;
        while(j < yv.size() && yv[j].first == yv[k].first) { mx = std::max(mx,yv[j].second); j++; }
        double expected = std::isfinite(step) && step > 0? 365.25 * 86400.0 / step : 0.0;
        if(expected <= 0 || (double)(j - k) >= min_fraction * expected) { years.push_back(yv[k].first); maxima.push_back(mx); }
        k = j;
    }
}

// ---------------------------------------------------------------------------------------------------------------
// quality of sensor data

enum QualityFlag { QOk = 0, QMissing = 1, QRange = 2, QSpike = 3, QStep = 4, QFlat = 5 };

struct QualityOptions
{
    std::vector<double> codes = {-9999.0,-999.0,9999.0,99999.0,999999.0,-99999.0};   // values that mean missing
    double min = -INFINITY, max = INFINITY;    // the plausible range
    int window = 7;                            // the half width of the window of the spike filter (0: none)
    double spike = 5.0;                        // a spike: further from the median than this many deviations (MAD * 1.4826)
    double max_step = 0.0;                     // the largest plausible change from one step to the next (0: none)
    int flat = 0;                              // flat: this many equal values after each other (0: none)
    double flat_tolerance = 0.0;
    bool flat_zero = false;                    // also flag runs of zeros (rain is often zero for long)
};

inline std::vector<int> QualityFlags(const std::vector<double> & v, const QualityOptions & o)
{
    size_t n = v.size();
    std::vector<int> f(n,QOk);
    for(size_t i = 0; i < n; i++)
    {
        if(!std::isfinite(v[i])) { f[i] = QMissing; continue; }
        for(double c : o.codes) if(v[i] == c) f[i] = QMissing;
        if(f[i] == QOk && (v[i] < o.min || v[i] > o.max)) f[i] = QRange;
    }
    if(o.window > 0)
    {
        std::vector<double> w;
        for(size_t i = 0; i < n; i++)
        {
            if(f[i] != QOk) continue;
            w.clear();
            size_t a = i >= (size_t)(o.window)? i - (size_t)(o.window) : 0, b = std::min(n - 1,i + (size_t)(o.window));
            for(size_t j = a; j <= b; j++) if(f[j] == QOk || f[j] == QSpike) w.push_back(v[j]);
            if(w.size() < 3) continue;
            size_t h = w.size() / 2;
            std::nth_element(w.begin(),w.begin() + (long)(h),w.end());
            double med = w[h];
            for(double & x : w) x = std::fabs(x - med);
            std::nth_element(w.begin(),w.begin() + (long)(h),w.end());
            double mad = 1.4826 * w[h];
            if(mad > 0.0 && std::fabs(v[i] - med) > o.spike * mad) f[i] = QSpike;
        }
    }
    if(o.max_step > 0.0)
    {
        size_t last = n;
        for(size_t i = 0; i < n; i++)
        {
            if(f[i] != QOk) continue;
            if(last < n && std::fabs(v[i] - v[last]) > o.max_step * (double)(i - last)) { f[i] = QStep; continue; }
            last = i;
        }
    }
    if(o.flat > 1)
    {
        for(size_t i = 0; i < n;)
        {
            size_t j = i + 1;
            while(j < n && f[j] == QOk && f[i] == QOk && std::fabs(v[j] - v[i]) <= o.flat_tolerance) j++;
            if(f[i] == QOk && (int)(j - i) >= o.flat && (o.flat_zero || v[i] != 0.0)) for(size_t k = i; k < j; k++) f[k] = QFlat;
            i = j;
        }
    }
    return f;
}

// the values with the flagged ones replaced: by the replacement value, or (interpolate) linearly between good
// neighbours (the replacement value where there is no good value on both sides)
inline std::vector<double> CleanSeries(const std::vector<double> & v, const std::vector<int> & flags, double replacement, bool interpolate = false)
{
    std::vector<double> o = v;
    size_t n = v.size(), last = n;
    for(size_t i = 0; i < n; i++)
    {
        if(flags[i] == QOk) { last = i; continue; }
        o[i] = replacement;
        if(!interpolate) continue;
        size_t next = i + 1;
        while(next < n && flags[next] != QOk) next++;
        if(last < n && next < n)
        {
            double t = (double)(i - last) / (double)(next - last);
            o[i] = v[last] + t * (v[next] - v[last]);
        }
    }
    return o;
}

inline const char * QualityName(int f)
{
    static const char * n[] = {"ok","missing","range","spike","step","flat"};
    return f >= 0 && f <= 5? n[f] : "?";
}

// ---------------------------------------------------------------------------------------------------------------
// correlation of lags

inline double Pearson(const std::vector<double> & x, const std::vector<double> & y, int lag = 0)
{
    double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
    size_t n = 0;
    for(long long i = 0; i < (long long)(x.size()); i++)
    {
        long long j = i + lag;
        if(j < 0 || j >= (long long)(y.size())) continue;
        double a = x[(size_t)i], b = y[(size_t)j];
        if(!std::isfinite(a) || !std::isfinite(b)) continue;
        sx += a; sy += b; sxx += a * a; syy += b * b; sxy += a * b; n++;
    }
    if(n < 3) return NaN();
    double cov = sxy - sx * sy / n, vx = sxx - sx * sx / n, vy = syy - sy * sy / n;
    return vx > 0 && vy > 0? cov / std::sqrt(vx * vy) : NaN();
}

// the correlation of x with y lagged (y later than x for a positive lag), lags from -max_lag to max_lag
inline std::vector<double> CrossCorrelation(const std::vector<double> & x, const std::vector<double> & y, int max_lag)
{
    std::vector<double> r;
    for(int l = -max_lag; l <= max_lag; l++) r.push_back(Pearson(x,y,l));
    return r;
}
inline std::vector<double> AutoCorrelation(const std::vector<double> & x, int max_lag)
{
    std::vector<double> r;
    for(int l = 0; l <= max_lag; l++) r.push_back(Pearson(x,x,l));
    return r;
}

// the period of a season from the autocorrelation (the lag of its highest peak from 2 to max_lag; 0: none clear)
inline int DetectPeriod(const std::vector<double> & x, int max_lag)
{
    max_lag = std::min(max_lag,(int)(x.size() / 2));
    if(max_lag < 4) return 0;
    std::vector<double> r = AutoCorrelation(x,max_lag);
    //(the first peak nearly as high as the highest: not a multiple of the period)
    double top = 0.2;
    for(int l = 2; l < max_lag; l++) if(r[(size_t)l] > r[(size_t)l - 1] && r[(size_t)l] >= r[(size_t)l + 1]) top = std::max(top,r[(size_t)l]);
    for(int l = 2; l < max_lag; l++) if(r[(size_t)l] > r[(size_t)l - 1] && r[(size_t)l] >= r[(size_t)l + 1] && r[(size_t)l] >= 0.85 * top && r[(size_t)l] > 0.2) return l;
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------
// forecasts

struct Forecast
{
    std::vector<double> mean, median, lower, upper;
    std::string method, info;
    double rmse = NaN();       // of the one step forecasts of the data
};

// the missing values filled linearly (the forecasts need a complete series)
inline std::vector<double> FillGaps(const std::vector<double> & v)
{
    std::vector<int> f(v.size(),QOk);
    for(size_t i = 0; i < v.size(); i++) if(!std::isfinite(v[i])) f[i] = QMissing;
    std::vector<double> o = CleanSeries(v,f,NaN(),true);
    //(the ends: the nearest value)
    size_t a = 0;
    while(a < o.size() && !std::isfinite(o[a])) a++;
    for(size_t i = 0; i < a && a < o.size(); i++) o[i] = o[a];
    size_t b = o.size();
    while(b > 0 && !std::isfinite(o[b - 1])) b--;
    for(size_t i = b; i < o.size() && b > 0; i++) o[i] = o[b - 1];
    return o;
}

// Holt-Winters with a damped trend and an additive season of period m (0: none)
struct HoltWinters
{
    double alpha = 0.3, beta = 0.05, gamma = 0.1, phi = 0.98;
    int m = 0;
    double level = 0, trend = 0;
    std::vector<double> season;
    std::vector<double> residuals;

    double Run(const std::vector<double> & x)
    {
        size_t n = x.size();
        residuals.clear();
        if(n < 3) return INFINITY;
        season.assign((size_t)(std::max(m,1)),0.0);
        size_t init = m > 0? std::min(n,(size_t)(m)) : 1;
        if(m > 0 && n >= (size_t)(2 * m))
        {
            double a = 0, b = 0;
            for(int i = 0; i < m; i++) { a += x[(size_t)i]; b += x[(size_t)(m + i)]; }
            level = a / m; trend = (b - a) / ((double)(m) * m);
            for(int i = 0; i < m; i++) season[(size_t)i] = x[(size_t)i] - level;
        }else
        {
            level = x[0]; trend = n > 1? x[1] - x[0] : 0.0;
            init = 1;
        }
        double sse = 0;
        for(size_t t = init; t < n; t++)
        {
            double s = m > 0? season[t % (size_t)(m)] : 0.0;
            double f = level + phi * trend + s;
            double e = x[t] - f;
            residuals.push_back(e);
            sse += e * e;
            double nl = alpha * (x[t] - s) + (1 - alpha) * (level + phi * trend);
            trend = beta * (nl - level) + (1 - beta) * phi * trend;
            if(m > 0) season[t % (size_t)(m)] = gamma * (x[t] - nl) + (1 - gamma) * s;
            level = nl;
        }
        return sse / std::max<size_t>(1,n - init);
    }
    void Fit(const std::vector<double> & x)
    {
        double best = INFINITY;
        HoltWinters b = *this;
        for(double a : {0.05,0.15,0.3,0.5,0.8}) for(double be : {0.0,0.02,0.1,0.3}) for(double g : m > 0? std::vector<double>{0.05,0.15,0.4} : std::vector<double>{0.0}) for(double p : {0.9,0.98,1.0})
        {
            HoltWinters h = *this;
            h.alpha = a; h.beta = be; h.gamma = g; h.phi = p;
            double e = h.Run(x);
            if(e < best) { best = e; b = h; }
        }
        *this = b;
        Run(x);
    }
    // a future path (noise: added to each step and carried into the states)
    std::vector<double> Path(size_t n_data, int horizon, const std::vector<double> * noise) const
    {
        double l = level, b = trend;
        std::vector<double> s = season, out;
        for(int h = 0; h < horizon; h++)
        {
            size_t t = n_data + (size_t)(h);
            double si = m > 0? s[t % (size_t)(m)] : 0.0;
            double f = l + phi * b + si;
            double e = noise? (*noise)[(size_t)h] : 0.0;
            double y = f + e;
            out.push_back(y);
            double nl = alpha * (y - si) + (1 - alpha) * (l + phi * b);
            b = beta * (nl - l) + (1 - beta) * phi * b;
            if(m > 0) s[t % (size_t)(m)] = gamma * (y - nl) + (1 - gamma) * si;
            l = nl;
        }
        return out;
    }
};

// least squares of a small system (normal equations, solved by elimination)
inline bool LeastSquares(const std::vector<std::vector<double>> & X, const std::vector<double> & y, std::vector<double> & beta)
{
    size_t p = X.empty()? 0 : X[0].size();
    std::vector<double> a(p * p,0.0), b(p,0.0);
    for(size_t i = 0; i < X.size(); i++) for(size_t j = 0; j < p; j++) { b[j] += X[i][j] * y[i]; for(size_t k = 0; k < p; k++) a[j * p + k] += X[i][j] * X[i][k]; }
    for(size_t j = 0; j < p; j++) a[j * p + j] += 1e-9 * (1.0 + a[j * p + j]);
    for(size_t c = 0; c < p; c++)
    {
        size_t piv = c;
        for(size_t r = c + 1; r < p; r++) if(std::fabs(a[r * p + c]) > std::fabs(a[piv * p + c])) piv = r;
        if(std::fabs(a[piv * p + c]) < 1e-300) return false;
        for(size_t k = 0; k < p; k++) std::swap(a[piv * p + k],a[c * p + k]);
        std::swap(b[piv],b[c]);
        for(size_t r = c + 1; r < p; r++) { double f = a[r * p + c] / a[c * p + c]; for(size_t k = c; k < p; k++) a[r * p + k] -= f * a[c * p + k]; b[r] -= f * b[c]; }
    }
    beta.assign(p,0.0);
    for(size_t r = p; r-- > 0;) { double s = b[r]; for(size_t k = r + 1; k < p; k++) s -= a[r * p + k] * beta[k]; beta[r] = s / a[r * p + r]; }
    return true;
}

// an autoregression of the values without their season (mean per phase of period m) and with a linear trend; the
// order up to max_order by AIC
struct SeasonalAR
{
    int m = 0, order = 1;
    bool trend = true;
    std::vector<double> phase_mean, coef;    // coef: constant, trend, then the lags
    double t0 = 0;
    std::vector<double> rest, residuals;

    void Fit(const std::vector<double> & x, int max_order)
    {
        size_t n = x.size();
        phase_mean.assign((size_t)(std::max(m,1)),0.0);
        std::vector<double> cnt(phase_mean.size(),0.0);
        double mean = std::accumulate(x.begin(),x.end(),0.0) / std::max<size_t>(1,n);
        for(size_t i = 0; i < n; i++) { size_t k = m > 0? i % (size_t)(m) : 0; phase_mean[k] += x[i]; cnt[k]++; }
        for(size_t k = 0; k < phase_mean.size(); k++) phase_mean[k] = cnt[k] > 0? phase_mean[k] / cnt[k] - (m > 0? mean : 0.0) : 0.0;
        if(m <= 0) phase_mean[0] = 0.0;
        rest.resize(n);
        for(size_t i = 0; i < n; i++) rest[i] = x[i] - phase_mean[m > 0? i % (size_t)(m) : 0];
        double best = INFINITY;
        max_order = std::max(1,std::min(max_order,(int)(n / 4)));
        for(int p = 1; p <= max_order; p++)
        {
            std::vector<std::vector<double>> X;
            std::vector<double> y;
            for(size_t t = (size_t)(max_order); t < n; t++)
            {
                std::vector<double> row = {1.0,trend? (double)(t) / (double)(n) : 0.0};
                for(int k = 1; k <= p; k++) row.push_back(rest[t - (size_t)(k)]);
                X.push_back(row); y.push_back(rest[t]);
            }
            std::vector<double> b;
            if(y.size() < (size_t)(p + 5) || !LeastSquares(X,y,b)) continue;
            double sse = 0;
            for(size_t i = 0; i < y.size(); i++) { double f = 0; for(size_t j = 0; j < b.size(); j++) f += b[j] * X[i][j]; sse += (y[i] - f) * (y[i] - f); }
            double aic = (double)(y.size()) * std::log(std::max(sse / y.size(),1e-300)) + 2.0 * (p + 2);
            if(aic < best) { best = aic; order = p; coef = b; }
        }
        t0 = (double)(n);
        residuals.clear();
        for(size_t t = (size_t)(order); t < n && !coef.empty(); t++) residuals.push_back(rest[t] - Step(rest,t,(double)(t) / t0));
    }
    double Step(const std::vector<double> & r, size_t t, double tt) const
    {
        double f = coef[0] + (trend? coef[1] * tt : 0.0);
        for(int k = 1; k <= order; k++) f += coef[(size_t)(k + 1)] * r[t - (size_t)(k)];
        return f;
    }
    std::vector<double> Path(int horizon, const std::vector<double> * noise) const
    {
        std::vector<double> r = rest, out;
        size_t n = rest.size();
        for(int h = 0; h < horizon; h++)
        {
            size_t t = n + (size_t)(h);
            double f = coef.empty()? r.back() : Step(r,t,(double)(t) / t0);
            if(noise) f += (*noise)[(size_t)h];
            r.push_back(f);
            out.push_back(f + phase_mean[m > 0? t % (size_t)(m) : 0]);
        }
        return out;
    }
};

// analogues: the k windows (length L) most similar to the last window (after removing their level), and what followed
// them; for each the continuation shifted to the last level
inline std::vector<std::vector<double>> Analogues(const std::vector<double> & x, int horizon, int L, int k)
{
    std::vector<std::vector<double>> out;
    long long n = (long long)(x.size());
    if(n < L + horizon + 2) return out;
    auto mean = [&](long long a) { double s = 0; for(int i = 0; i < L; i++) s += x[(size_t)(a + i)]; return s / L; };
    double ml = mean(n - L);
    std::vector<std::pair<double,long long>> d;
    long long first = std::max(0LL,n - L - horizon - 20000);
    for(long long a = first; a + L + horizon <= n; a++)
    {
        double ma = mean(a), s = 0;
        for(int i = 0; i < L; i++) { double e = (x[(size_t)(a + i)] - ma) - (x[(size_t)(n - L + i)] - ml); s += e * e; }
        d.push_back({s,a});
    }
    size_t kk = std::min((size_t)(k),d.size());
    std::partial_sort(d.begin(),d.begin() + (long)(kk),d.end());
    for(size_t j = 0; j < kk; j++)
    {
        long long a = d[j].second;
        double last = x[(size_t)(a + L - 1)];
        std::vector<double> c;
        for(int h = 0; h < horizon; h++) c.push_back(x[(size_t)(a + L + h)] - last + x[(size_t)(n - 1)]);
        out.push_back(c);
    }
    return out;
}

// the quantile of sorted values
inline double SortedQuantile(const std::vector<double> & s, double q)
{
    if(s.empty()) return NaN();
    double p = q * (double)(s.size() - 1);
    size_t i = (size_t)(std::floor(p));
    if(i + 1 >= s.size()) return s.back();
    return s[i] + (p - (double)(i)) * (s[i + 1] - s[i]);
}

// a forecast of horizon steps; period: the season in steps (0: none, -1: found from the autocorrelation); method:
// holtwinters, ar, analogues or ensemble; confidence: of the band (0.9: 5 to 95 %); paths: simulated futures
inline Forecast ForecastSeries(const std::vector<double> & values, int horizon, int period = -1, const std::string & method = "ensemble",
                               double confidence = 0.9, int paths = 500, unsigned seed = 1, double lower_bound = -INFINITY)
{
    Forecast fc;
    fc.method = method;
    std::vector<double> x = FillGaps(values);
    size_t n = x.size();
    if(n < 8 || horizon < 1) { fc.info = "At least 8 values and a horizon of 1 step"; return fc; }
    if(period < 0) period = DetectPeriod(x,(int)(std::min<size_t>(n / 2,400)));
    if(period > 0 && n < (size_t)(2 * period)) period = 0;
    std::mt19937 rng(seed);
    std::vector<std::vector<double>> sims;
    double sse = 0;
    size_t ne = 0;
    auto draw = [&](const std::vector<double> & res) -> std::vector<double>
    {
        std::vector<double> e((size_t)(horizon),0.0);
        if(res.empty()) return e;
        std::uniform_int_distribution<size_t> u(0,res.size() - 1);
        for(double & v : e) v = res[u(rng)];
        return e;
    };
    bool all = method == "ensemble";
    int each = all? std::max(1,paths / 3) : paths;
    if(all || method == "holtwinters")
    {
        HoltWinters hw;
        hw.m = period;
        hw.Fit(x);
        for(double r : hw.residuals) { sse += r * r; ne++; }
        for(int p = 0; p < each; p++) { std::vector<double> e = draw(hw.residuals); sims.push_back(hw.Path(n,horizon,&e)); }
        fc.info += "Holt-Winters alpha " + std::to_string(hw.alpha).substr(0,4) + " beta " + std::to_string(hw.beta).substr(0,4) + " gamma " + std::to_string(hw.gamma).substr(0,4) + " phi " + std::to_string(hw.phi).substr(0,4) + "; ";
    }
    if(all || method == "ar")
    {
        SeasonalAR ar;
        ar.m = period;
        ar.Fit(x,std::min(24,std::max(2,period > 0? period / 2 : 12)));
        for(double r : ar.residuals) { sse += r * r; ne++; }
        for(int p = 0; p < each; p++) { std::vector<double> e = draw(ar.residuals); sims.push_back(ar.Path(horizon,&e)); }
        fc.info += "autoregression of order " + std::to_string(ar.order) + "; ";
    }
    if(all || method == "analogues")
    {
        int L = std::max(4,std::min((int)(n / 10),period > 0? period : 24));
        std::vector<std::vector<double>> an = Analogues(x,horizon,L,std::max(10,std::min(50,(int)(n / 20))));
        if(!an.empty())
        {
            std::uniform_int_distribution<size_t> u(0,an.size() - 1);
            for(int p = 0; p < each; p++) sims.push_back(an[u(rng)]);
            fc.info += "analogues of " + std::to_string(an.size()) + " windows of " + std::to_string(L) + " steps; ";
        }
    }
    if(sims.empty()) { fc.info = "No method " + method + " (holtwinters, ar, analogues or ensemble)"; return fc; }
    fc.info += period > 0? "season of " + std::to_string(period) + " steps" : "no season";
    fc.rmse = ne > 0? std::sqrt(sse / ne) : NaN();
    double lo = 0.5 * (1.0 - confidence), hi = 1.0 - lo;
    std::vector<double> col;
    for(int h = 0; h < horizon; h++)
    {
        col.clear();
        for(const auto & s : sims) col.push_back(std::max(lower_bound,s[(size_t)h]));
        std::sort(col.begin(),col.end());
        fc.mean.push_back(std::accumulate(col.begin(),col.end(),0.0) / col.size());
        fc.median.push_back(SortedQuantile(col,0.5));
        fc.lower.push_back(SortedQuantile(col,lo));
        fc.upper.push_back(SortedQuantile(col,hi));
    }
    return fc;
}

// ---------------------------------------------------------------------------------------------------------------
// synthetic series

// length values like the data: per phase of the period (0: none) the distribution of the values, the steps linked
// by an autoregression of the normal scores; phase0: the phase of the first value
inline std::vector<double> SyntheticSeries(const std::vector<double> & values, size_t length, int period, unsigned seed = 1, int phase0 = 0)
{
    std::vector<double> x = FillGaps(values);
    size_t n = x.size();
    std::vector<double> out;
    if(n < 8) return out;
    if(period < 0) period = DetectPeriod(x,(int)(std::min<size_t>(n / 2,400)));
    int m = std::max(1,period);
    //(a linear trend is removed: the synthetic series is stationary, around the mean of the data)
    {
        double st = 0, sx = 0, stt = 0, stx = 0;
        for(size_t i = 0; i < n; i++) { st += (double)(i); sx += x[i]; stt += (double)(i) * i; stx += (double)(i) * x[i]; }
        double b = (n * stx - st * sx) / std::max(1e-300,n * stt - st * st);
        for(size_t i = 0; i < n; i++) x[i] -= b * ((double)(i) - st / n);
    }
    //the values of each phase (with the neighbouring phases when there are few), sorted
    std::vector<std::vector<double>> ph((size_t)(m));
    for(size_t i = 0; i < n; i++) ph[i % (size_t)(m)].push_back(x[i]);
    int widen = 0;
    while(m > 1 && ph[0].size() * (size_t)(2 * widen + 1) < 30 && widen < m / 2) widen++;
    std::vector<std::vector<double>> dist((size_t)(m));
    for(int k = 0; k < m; k++)
    {
        for(int w = -widen; w <= widen; w++) { const auto & v = ph[(size_t)(((k + w) % m + m) % m)]; dist[(size_t)k].insert(dist[(size_t)k].end(),v.begin(),v.end()); }
        std::sort(dist[(size_t)k].begin(),dist[(size_t)k].end());
    }
    //the normal scores of the data (rank in its phase) and their autoregression
    auto ncdfinv = [](double p)
    {
        p = std::clamp(p,1e-9,1 - 1e-9);
        //(Acklam)
        static const double a[] = {-3.969683028665376e+01,2.209460984245205e+02,-2.759285104469687e+02,1.383577518672690e+02,-3.066479806614716e+01,2.506628277459239e+00};
        static const double b[] = {-5.447609879822406e+01,1.615858368580409e+02,-1.556989798598866e+02,6.680131188771972e+01,-1.328068155288572e+01};
        static const double c[] = {-7.784894002430293e-03,-3.223964580411365e-01,-2.400758277161838e+00,-2.549732539343734e+00,4.374664141464968e+00,2.938163982698783e+00};
        static const double d[] = {7.784695709041462e-03,3.224671290700398e-01,2.445134137142996e+00,3.754408661907416e+00};
        double q, r;
        if(p < 0.02425) { q = std::sqrt(-2 * std::log(p)); return (((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1); }
        if(p > 1 - 0.02425) { q = std::sqrt(-2 * std::log(1 - p)); return -(((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1); }
        q = p - 0.5; r = q * q;
        return (((((a[0] * r + a[1]) * r + a[2]) * r + a[3]) * r + a[4]) * r + a[5]) * q / (((((b[0] * r + b[1]) * r + b[2]) * r + b[3]) * r + b[4]) * r + 1);
    };
    std::vector<double> z(n);
    for(size_t i = 0; i < n; i++)
    {
        const auto & s = dist[i % (size_t)(m)];
        auto lo = std::lower_bound(s.begin(),s.end(),x[i]), hi = std::upper_bound(s.begin(),s.end(),x[i]);
        double rank = 0.5 * ((double)(lo - s.begin()) + (double)(hi - s.begin()));
        z[i] = ncdfinv((rank + 0.5) / ((double)(s.size()) + 1.0));
    }
    SeasonalAR ar;
    ar.m = 0;
    ar.trend = false;
    ar.Fit(z,std::min(10,(int)(n / 10) + 1));
    std::mt19937 rng(seed);
    std::uniform_int_distribution<size_t> u(0,std::max<size_t>(1,ar.residuals.size()) - 1);
    std::vector<double> r(ar.coef.empty()? 1 : (size_t)(ar.order),0.0);
    auto ncdf = [](double v) { return 0.5 * std::erfc(-v / std::sqrt(2.0)); };
    //(a spin up of 100 steps)
    for(size_t t = 0; t < length + 100; t++)
    {
        double f = 0;
        if(!ar.coef.empty()) { f = ar.coef[0]; for(int k = 1; k <= ar.order; k++) f += ar.coef[(size_t)(k + 1)] * r[r.size() - (size_t)(k)]; }
        f += ar.residuals.empty()? 0.0 : ar.residuals[u(rng)];
        r.push_back(f);
        if(r.size() > 64) r.erase(r.begin(),r.begin() + 32);
        if(t < 100) continue;
        size_t k = (size_t)(((long long)(t - 100) + phase0) % m);
        out.push_back(SortedQuantile(dist[k],ncdf(f)));
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// stochastic rain

struct RainModel
{
    double step = 86400.0;            // seconds of a step of the data
    bool dates = true;                // seasons are months (else seasons of `period` steps)
    int seasons = 12, period = 0;
    double wet = 0.1;                 // the smallest wet amount
    std::vector<double> p01, p11, shape, scale;   // per season: dry to wet, wet to wet, gamma of the wet amounts
    std::string info;
};

// a gamma distribution by the moments of the logarithms (Thom's estimate of the maximum likelihood)
inline void GammaFit(const std::vector<double> & v, double & shape, double & scale)
{
    double s = 0, sl = 0;
    size_t n = 0;
    for(double a : v) if(a > 0) { s += a; sl += std::log(a); n++; }
    if(n < 2) { shape = 1.0; scale = n > 0? s / n : 1.0; return; }
    double m = s / n, A = std::log(m) - sl / n;
    shape = A > 1e-9? (1.0 + std::sqrt(1.0 + 4.0 * A / 3.0)) / (4.0 * A) : 50.0;
    shape = std::clamp(shape,0.05,50.0);
    scale = m / shape;
}

inline int RainSeason(const RainModel & md, double t, size_t i)
{
    if(md.dates) return MonthOf(t) - 1;
    return md.period > 0? (int)((i % (size_t)(md.period)) * (size_t)(md.seasons) / (size_t)(md.period)) : 0;
}

// the model from the station data (times in seconds, NaN: missing)
inline RainModel FitRain(const std::vector<double> & t, const std::vector<double> & v, double wet, bool dates, int period = 0, int seasons = 12)
{
    RainModel md;
    md.wet = wet; md.dates = dates; md.period = period;
    md.seasons = dates? 12 : (period > 0? std::max(1,std::min(seasons,period)) : 1);
    md.step = TimeStep(t);
    if(!std::isfinite(md.step)) md.step = 86400.0;
    size_t S = (size_t)(md.seasons);
    std::vector<double> n00(S,0), n01(S,0), n10(S,0), n11(S,0);
    std::vector<std::vector<double>> amounts(S);
    for(size_t i = 0; i < v.size(); i++)
    {
        if(!std::isfinite(v[i]) || v[i] < 0) continue;
        size_t s = (size_t)(RainSeason(md,t[i],i));
        bool w = v[i] >= wet;
        if(w) amounts[s].push_back(v[i]);
        if(i == 0 || !std::isfinite(v[i - 1]) || v[i - 1] < 0) continue;
        bool pw = v[i - 1] >= wet;
        if(pw) (w? n11 : n10)[s]++; else (w? n01 : n00)[s]++;
    }
    for(size_t s = 0; s < S; s++)
    {
        md.p01.push_back((n01[s] + 0.5) / (n00[s] + n01[s] + 1.0));
        md.p11.push_back((n11[s] + 0.5) / (n10[s] + n11[s] + 1.0));
        std::vector<double> ex;
        for(double a : amounts[s]) ex.push_back(a - wet + 1e-6);
        double sh, sc;
        GammaFit(ex,sh,sc);
        md.shape.push_back(sh); md.scale.push_back(sc);
    }
    md.info = std::to_string(S) + " seasons, step " + std::to_string((long long)(md.step)) + " s";
    return md;
}

// rain from t0 for steps steps of the model; split: every step split in this many (a random cascade: Dirichlet
// weights with concentration alpha; 1: none); join: sums of this many steps (1: none)
inline std::vector<double> GenerateRain(const RainModel & md, double t0, size_t steps, unsigned seed, int split = 1, double alpha = 0.5, int join = 1)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> u(0.0,1.0);
    std::vector<double> out;
    bool wet = false;
    std::vector<std::gamma_distribution<double>> g;
    for(size_t s = 0; s < md.shape.size(); s++) g.emplace_back(md.shape[s],md.scale[s]);
    std::gamma_distribution<double> dir(std::max(alpha,1e-3),1.0);
    double acc = 0;
    int nj = 0;
    for(size_t i = 0; i < steps; i++)
    {
        double t = t0 + (double)(i) * md.step;
        size_t s = (size_t)(std::clamp(RainSeason(md,t,i),0,md.seasons - 1));
        wet = u(rng) < (wet? md.p11[s] : md.p01[s]);
        double a = wet? md.wet + g[s](rng) : 0.0;
        if(split > 1)
        {
            std::vector<double> w((size_t)(split));
            double sum = 0;
            for(double & x : w) { x = a > 0? dir(rng) : 0.0; sum += x; }
            for(double x : w) out.push_back(sum > 0? a * x / sum : 0.0);
            continue;
        }
        if(join > 1)
        {
            acc += a;
            if(++nj == join) { out.push_back(acc); acc = 0; nj = 0; }
            continue;
        }
        out.push_back(a);
    }
    return out;
}

}

#endif
