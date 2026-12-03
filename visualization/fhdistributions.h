#ifndef FHDISTRIBUTIONS_H
#define FHDISTRIBUTIONS_H

/*
 * Probability distributions for frequency analysis (floods, rainfall, wind, droughts): fitting, pdf, cdf, quantiles,
 * return levels and periods with confidence bounds, and the comparison of distributions.
 *   normal, lognormal (of ln x), exponential (2 parameters), gamma (MLE), gumbel, gev, pearson3, logpearson3 (Pearson III
 *   of log10 x, as Bulletin 17), weibull (2 parameters, MLE), gpd (generalized Pareto, for peaks over a threshold)
 * The distributions of extremes are fitted with L-moments (Hosking and Wallis 1997), the others with maximum
 * likelihood. Bounds: parametric bootstrap. Comparison: log-likelihood and AIC, Kolmogorov-Smirnov D,
 * Anderson-Darling A2 and the probability plot correlation (PPCC).
 * Also histograms of two variables (joint frequencies, for example depth and velocity).
 */

#include <string>
#include <vector>
#include <cmath>
#include <random>
#include <numeric>
#include <algorithm>
#include <limits>
#include <sstream>
#include <functional>

namespace fhdist
{

const double PI = 3.14159265358979323846;
const double EULER = 0.5772156649015329;
const double NaN = std::numeric_limits<double>::quiet_NaN();

// --- special functions -----------------------------------------------------------------------------------------------

inline double NormCdf(double z) { return 0.5 * std::erfc(-z / std::sqrt(2.0)); }
// the inverse of the normal distribution (Acklam, refined with one Newton step)
inline double NormInv(double p)
{
    if(p <= 0) return -INFINITY;
    if(p >= 1) return INFINITY;
    static const double a[] = {-3.969683028665376e+01,2.209460984245205e+02,-2.759285104469687e+02,1.383577518672690e+02,-3.066479806614716e+01,2.506628277459239e+00};
    static const double b[] = {-5.447609879822406e+01,1.615858368580409e+02,-1.556989798598866e+02,6.680131188771972e+01,-1.328068155288572e+01};
    static const double c[] = {-7.784894002430293e-03,-3.223964580411365e-01,-2.400758277161838e+00,-2.549732539343734e+00,4.374664141464968e+00,2.938163982698783e+00};
    static const double d[] = {7.784695709041462e-03,3.224671290700398e-01,2.445134137142996e+00,3.754408661907416e+00};
    double q, x;
    if(p < 0.02425) { q = std::sqrt(-2 * std::log(p)); x = (((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1); }
    else if(p > 1 - 0.02425) { q = std::sqrt(-2 * std::log(1 - p)); x = -(((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1); }
    else { q = p - 0.5; double r = q * q; x = (((((a[0] * r + a[1]) * r + a[2]) * r + a[3]) * r + a[4]) * r + a[5]) * q / (((((b[0] * r + b[1]) * r + b[2]) * r + b[3]) * r + b[4]) * r + 1); }
    double e = NormCdf(x) - p;
    double u = e * std::sqrt(2 * PI) * std::exp(x * x / 2);
    return x - u / (1 + x * u / 2);
}

// the regularized lower incomplete gamma function P(a, x)
inline double GammaP(double a, double x)
{
    if(x <= 0) return 0.0;
    if(a <= 0) return 1.0;
    double gln = std::lgamma(a);
    if(x < a + 1)
    {
        double ap = a, sum = 1.0 / a, del = sum;
        for(int n = 0; n < 1000; n++) { ap += 1; del *= x / ap; sum += del; if(std::fabs(del) < std::fabs(sum) * 1e-15) break; }
        return sum * std::exp(-x + a * std::log(x) - gln);
    }
    double b = x + 1 - a, c = 1e300, d = 1 / b, h = d;
    for(int i = 1; i < 1000; i++)
    {
        double an = -i * (i - a);
        b += 2;
        d = an * d + b; if(std::fabs(d) < 1e-300) d = 1e-300;
        c = b + an / c; if(std::fabs(c) < 1e-300) c = 1e-300;
        d = 1 / d;
        double del = d * c;
        h *= del;
        if(std::fabs(del - 1) < 1e-15) break;
    }
    return 1.0 - std::exp(-x + a * std::log(x) - gln) * h;
}

inline double Digamma(double x)
{
    double r = 0;
    while(x < 6) { r -= 1 / x; x += 1; }
    double f = 1 / (x * x);
    return r + std::log(x) - 0.5 / x - f * (1.0 / 12 - f * (1.0 / 120 - f * (1.0 / 252 - f * (1.0 / 240 - f / 132))));
}

// --- L-moments --------------------------------------------------------------------------------------------------------

// sample L-moments l1, l2 and the ratios t3, t4 (unbiased probability weighted moments)
inline bool LMoments(std::vector<double> x, double & l1, double & l2, double & t3, double & t4)
{
    size_t n = x.size();
    if(n < 4) return false;
    std::sort(x.begin(),x.end());
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0;
    for(size_t j = 0; j < n; j++)
    {
        double i = (double)(j);
        b0 += x[j];
        b1 += x[j] * i / (n - 1);
        b2 += x[j] * i * (i - 1) / ((n - 1.0) * (n - 2.0));
        b3 += x[j] * i * (i - 1) * (i - 2) / ((n - 1.0) * (n - 2.0) * (n - 3.0));
    }
    b0 /= n; b1 /= n; b2 /= n; b3 /= n;
    l1 = b0;
    l2 = 2 * b1 - b0;
    double l3 = 6 * b2 - 6 * b1 + b0, l4 = 20 * b3 - 30 * b2 + 12 * b1 - b0;
    if(!(l2 > 0)) return false;
    t3 = l3 / l2;
    t4 = l4 / l2;
    return true;
}

// --- the distributions ----------------------------------------------------------------------------------------------

struct Dist
{
    std::string name;
    std::vector<double> p;          // parameters (see Names)
    bool ok = false;
};

inline const std::vector<std::string> & All() { static std::vector<std::string> v = {"normal","lognormal","exponential","gamma","gumbel","gev","pearson3","logpearson3","weibull","gpd"}; return v; }

inline std::string Names(const std::string & d)
{
    if(d == "normal") return "mean, sd";
    if(d == "lognormal") return "mean of ln x, sd of ln x";
    if(d == "exponential") return "location, scale";
    if(d == "gamma") return "shape, scale";
    if(d == "gumbel") return "location, scale";
    if(d == "gev") return "location, scale, shape (xi; > 0 heavy tail)";
    if(d == "pearson3") return "mean, sd, skew";
    if(d == "logpearson3") return "mean, sd, skew of log10 x";
    if(d == "weibull") return "shape, scale";
    if(d == "gpd") return "location, scale, shape (xi)";
    return "";
}

inline int NParams(const std::string & d) { return (d == "gev" || d == "pearson3" || d == "logpearson3" || d == "gpd")? 3 : 2; }

// Pearson III with mean m, sd s, skew g: a gamma of shape 4/g^2 shifted and scaled
inline double P3Cdf(double x, double m, double s, double g)
{
    if(std::fabs(g) < 1e-6) return NormCdf((x - m) / s);
    double a = 4 / (g * g), b = 0.5 * s * std::fabs(g), xi = m - 2 * s / g;
    if(g > 0) return x <= xi? 0.0 : GammaP(a,(x - xi) / b);
    return x >= xi? 1.0 : 1.0 - GammaP(a,(xi - x) / b);
}
inline double P3Pdf(double x, double m, double s, double g)
{
    if(std::fabs(g) < 1e-6) { double z = (x - m) / s; return std::exp(-0.5 * z * z) / (s * std::sqrt(2 * PI)); }
    double a = 4 / (g * g), b = 0.5 * s * std::fabs(g), xi = m - 2 * s / g;
    double y = g > 0? (x - xi) / b : (xi - x) / b;
    if(y <= 0) return 0.0;
    return std::exp((a - 1) * std::log(y) - y - std::lgamma(a)) / b;
}

inline double Cdf(const Dist & d, double x)
{
    const std::vector<double> & p = d.p;
    if(!d.ok) return NaN;
    if(d.name == "normal") return NormCdf((x - p[0]) / p[1]);
    if(d.name == "lognormal") return x <= 0? 0.0 : NormCdf((std::log(x) - p[0]) / p[1]);
    if(d.name == "exponential") return x <= p[0]? 0.0 : 1 - std::exp(-(x - p[0]) / p[1]);
    if(d.name == "gamma") return x <= 0? 0.0 : GammaP(p[0],x / p[1]);
    if(d.name == "gumbel") return std::exp(-std::exp(-(x - p[0]) / p[1]));
    if(d.name == "gev")
    {
        double z = (x - p[0]) / p[1], k = p[2];
        if(std::fabs(k) < 1e-9) return std::exp(-std::exp(-z));
        double t = 1 + k * z;
        if(t <= 0) return k > 0? 0.0 : 1.0;
        return std::exp(-std::pow(t,-1 / k));
    }
    if(d.name == "pearson3") return P3Cdf(x,p[0],p[1],p[2]);
    if(d.name == "logpearson3") return x <= 0? 0.0 : P3Cdf(std::log10(x),p[0],p[1],p[2]);
    if(d.name == "weibull") return x <= 0? 0.0 : 1 - std::exp(-std::pow(x / p[1],p[0]));
    if(d.name == "gpd")
    {
        double z = (x - p[0]) / p[1], k = p[2];
        if(z <= 0) return 0.0;
        if(std::fabs(k) < 1e-9) return 1 - std::exp(-z);
        double t = 1 + k * z;
        if(t <= 0) return 1.0;
        return 1 - std::pow(t,-1 / k);
    }
    return NaN;
}

inline double Pdf(const Dist & d, double x)
{
    const std::vector<double> & p = d.p;
    if(!d.ok) return NaN;
    if(d.name == "normal") { double z = (x - p[0]) / p[1]; return std::exp(-0.5 * z * z) / (p[1] * std::sqrt(2 * PI)); }
    if(d.name == "lognormal") { if(x <= 0) return 0.0; double z = (std::log(x) - p[0]) / p[1]; return std::exp(-0.5 * z * z) / (x * p[1] * std::sqrt(2 * PI)); }
    if(d.name == "exponential") return x < p[0]? 0.0 : std::exp(-(x - p[0]) / p[1]) / p[1];
    if(d.name == "gamma") return x <= 0? 0.0 : std::exp((p[0] - 1) * std::log(x / p[1]) - x / p[1] - std::lgamma(p[0])) / p[1];
    if(d.name == "gumbel") { double z = (x - p[0]) / p[1]; return std::exp(-z - std::exp(-z)) / p[1]; }
    if(d.name == "gev")
    {
        double z = (x - p[0]) / p[1], k = p[2];
        if(std::fabs(k) < 1e-9) return std::exp(-z - std::exp(-z)) / p[1];
        double t = 1 + k * z;
        if(t <= 0) return 0.0;
        return std::pow(t,-1 / k - 1) * std::exp(-std::pow(t,-1 / k)) / p[1];
    }
    if(d.name == "pearson3") return P3Pdf(x,p[0],p[1],p[2]);
    if(d.name == "logpearson3") return x <= 0? 0.0 : P3Pdf(std::log10(x),p[0],p[1],p[2]) / (x * std::log(10.0));
    if(d.name == "weibull") return x <= 0? 0.0 : (p[0] / p[1]) * std::pow(x / p[1],p[0] - 1) * std::exp(-std::pow(x / p[1],p[0]));
    if(d.name == "gpd")
    {
        double z = (x - p[0]) / p[1], k = p[2];
        if(z < 0) return 0.0;
        if(std::fabs(k) < 1e-9) return std::exp(-z) / p[1];
        double t = 1 + k * z;
        return t <= 0? 0.0 : std::pow(t,-1 / k - 1) / p[1];
    }
    return NaN;
}

// the quantile: the value that is not exceeded with probability q
inline double Quantile(const Dist & d, double q)
{
    const std::vector<double> & p = d.p;
    if(!d.ok || !(q > 0 && q < 1)) return q == 0? -INFINITY : (q == 1? INFINITY : NaN);
    if(d.name == "normal") return p[0] + p[1] * NormInv(q);
    if(d.name == "lognormal") return std::exp(p[0] + p[1] * NormInv(q));
    if(d.name == "exponential") return p[0] - p[1] * std::log(1 - q);
    if(d.name == "gumbel") return p[0] - p[1] * std::log(-std::log(q));
    if(d.name == "gev") { double y = -std::log(q); return std::fabs(p[2]) < 1e-9? p[0] - p[1] * std::log(y) : p[0] + p[1] * (std::pow(y,-p[2]) - 1) / p[2]; }
    if(d.name == "weibull") return p[1] * std::pow(-std::log(1 - q),1 / p[0]);
    if(d.name == "gpd") return std::fabs(p[2]) < 1e-9? p[0] - p[1] * std::log(1 - q) : p[0] + p[1] * (std::pow(1 - q,-p[2]) - 1) / p[2];
    //(the others: bisection on the cdf, started from the normal approximation)
    double lo, hi;
    if(d.name == "pearson3" || d.name == "logpearson3") { double c = p[0] + p[1] * NormInv(q); lo = c - 10 * p[1]; hi = c + 10 * p[1]; if(d.name == "logpearson3") { lo = std::pow(10.0,lo); hi = std::pow(10.0,hi); } }
    else { double m = p[0] * p[1], s = std::sqrt(p[0]) * p[1]; lo = std::max(0.0,m - 10 * s); hi = m + 20 * s; }
    for(int i = 0; i < 60 && Cdf(d,hi) < q; i++) hi = hi > 0? hi * 2 : hi + 1;
    for(int i = 0; i < 60 && Cdf(d,lo) > q; i++) lo = lo > 0? lo / 2 : lo * 2 - 1;
    for(int i = 0; i < 200; i++)
    {
        double m = 0.5 * (lo + hi);
        if(Cdf(d,m) < q) lo = m; else hi = m;
        if(std::fabs(hi - lo) <= 1e-12 * (1 + std::fabs(m))) break;
    }
    return 0.5 * (lo + hi);
}

// --- fitting ----------------------------------------------------------------------------------------------------------

inline void MeanSd(const std::vector<double> & x, double & m, double & s, double & g)
{
    size_t n = x.size();
    m = std::accumulate(x.begin(),x.end(),0.0) / n;
    double s2 = 0, s3 = 0;
    for(double v : x) { s2 += (v - m) * (v - m); s3 += (v - m) * (v - m) * (v - m); }
    s = std::sqrt(s2 / (n - 1));
    g = n > 2 && s > 0? n * s3 / ((n - 1.0) * (n - 2.0) * s * s * s) : 0.0;
}

// Pearson III from L-moments (Hosking and Wallis, appendix)
inline bool P3FromL(double l1, double l2, double t3, double & m, double & s, double & g)
{
    double t = std::fabs(t3), a;
    if(t < 1e-6) { m = l1; s = l2 * std::sqrt(PI); g = 0; return true; }
    if(t < 1.0 / 3) { double z = 3 * PI * t * t; a = (1 + 0.2906 * z) / (z + 0.1882 * z * z + 0.0442 * z * z * z); }
    else { double z = 1 - t; a = (0.36067 * z - 0.59567 * z * z + 0.25361 * z * z * z) / (1 - 2.78861 * z + 2.56096 * z * z - 0.77045 * z * z * z); }
    if(!(a > 0) || t >= 1) return false;
    g = 2 / std::sqrt(a) * (t3 > 0? 1 : -1);
    s = l2 * std::sqrt(PI) * std::sqrt(a) * std::exp(std::lgamma(a) - std::lgamma(a + 0.5));
    m = l1;
    return true;
}

inline Dist Fit(const std::string & name, const std::vector<double> & values, std::string & err)
{
    Dist d;
    d.name = name;
    std::vector<double> x;
    for(double v : values) if(std::isfinite(v)) x.push_back(v);
    size_t n = x.size();
    if(n < 3) { err = "At least 3 values"; return d; }
    double l1, l2, t3, t4;
    auto positive = [&](){ for(double v : x) if(!(v > 0)) { err = name + " needs values above 0"; return false; } return true; };
    if(name == "normal") { double m, s, g; MeanSd(x,m,s,g); d.p = {m,s}; d.ok = s > 0; }
    else if(name == "lognormal")
    {
        if(!positive()) return d;
        std::vector<double> y;
        for(double v : x) y.push_back(std::log(v));
        double m, s, g;
        MeanSd(y,m,s,g);
        d.p = {m,s}; d.ok = s > 0;
    }else if(name == "exponential")
    {
        double mn = *std::min_element(x.begin(),x.end()), m = std::accumulate(x.begin(),x.end(),0.0) / n;
        //(the location just below the smallest value: unbiased, as n / (n - 1))
        double sc = (m - mn) * n / (n - 1.0), loc = mn - sc / n;
        d.p = {loc,sc}; d.ok = sc > 0;
    }else if(name == "gamma")
    {
        if(!positive()) return d;
        double m = 0, lm = 0;
        for(double v : x) { m += v; lm += std::log(v); }
        m /= n; lm /= n;
        double s = std::log(m) - lm;
        if(!(s > 0)) { err = "The values are all the same"; return d; }
        double k = (3 - s + std::sqrt((s - 3) * (s - 3) + 24 * s)) / (12 * s);
        for(int i = 0; i < 50; i++) { double dk = (std::log(k) - Digamma(k) - s) / (1 / k - (Digamma(k + 1e-6) - Digamma(k - 1e-6)) / 2e-6); k -= dk; if(k <= 0) { k = 1e-3; break; } if(std::fabs(dk) < 1e-12 * k) break; }
        d.p = {k,m / k}; d.ok = true;
    }else if(name == "gumbel")
    {
        if(!LMoments(x,l1,l2,t3,t4)) { err = "Too few or equal values"; return d; }
        double a = l2 / std::log(2.0);
        d.p = {l1 - EULER * a,a}; d.ok = true;
    }else if(name == "gev")
    {
        if(!LMoments(x,l1,l2,t3,t4)) { err = "Too few or equal values"; return d; }
        //(Hosking 1985; k of Hosking = -xi)
        double c = 2 / (3 + t3) - std::log(2.0) / std::log(3.0);
        double k = 7.8590 * c + 2.9554 * c * c;
        double a = l2 * k / ((1 - std::pow(2.0,-k)) * std::tgamma(1 + k));
        double xi = l1 - a * (1 - std::tgamma(1 + k)) / k;
        if(std::fabs(k) < 1e-6) { a = l2 / std::log(2.0); xi = l1 - EULER * a; }
        d.p = {xi,a,-k}; d.ok = a > 0 && std::isfinite(xi);
    }else if(name == "pearson3" || name == "logpearson3")
    {
        std::vector<double> y = x;
        if(name == "logpearson3") { if(!positive()) return d; for(double & v : y) v = std::log10(v); }
        if(!LMoments(y,l1,l2,t3,t4)) { err = "Too few or equal values"; return d; }
        double m, s, g;
        if(!P3FromL(l1,l2,t3,m,s,g)) { err = "The skew is too large for Pearson III"; return d; }
        d.p = {m,s,g}; d.ok = s > 0;
    }else if(name == "weibull")
    {
        if(!positive()) return d;
        std::vector<double> lx;
        for(double v : x) lx.push_back(std::log(v));
        double mlx = std::accumulate(lx.begin(),lx.end(),0.0) / n;
        double k = 1.2;
        for(int i = 0; i < 100; i++)
        {
            double a = 0, b = 0, c = 0;
            for(size_t j = 0; j < n; j++) { double w = std::pow(x[j],k); a += w * lx[j]; b += w; c += w * lx[j] * lx[j]; }
            double f = a / b - 1 / k - mlx, df = (c / b - (a / b) * (a / b)) + 1 / (k * k);
            double nk = k - f / df;
            if(!(nk > 0)) nk = k / 2;
            if(std::fabs(nk - k) < 1e-12 * k) { k = nk; break; }
            k = nk;
        }
        double b = 0;
        for(double v : x) b += std::pow(v,k);
        d.p = {k,std::pow(b / n,1 / k)}; d.ok = std::isfinite(k) && k > 0;
    }else if(name == "gpd")
    {
        if(!LMoments(x,l1,l2,t3,t4)) { err = "Too few or equal values"; return d; }
        double k = (1 - 3 * t3) / (1 + t3);       // (Hosking: k = -xi)
        double a = (1 + k) * (2 + k) * l2;
        double loc = l1 - (2 + k) * l2;
        d.p = {loc,a,-k}; d.ok = a > 0;
    }else { err = "No distribution " + name + " (" + [](){ std::string s; for(const std::string & a : All()) s += (s.empty()? "" : ", ") + a; return s; }() + ")"; return d; }
    if(!d.ok && err.empty()) err = "The " + name + " distribution does not fit these values";
    return d;
}

// --- goodness of fit ----------------------------------------------------------------------------------------------------

struct Goodness
{
    double loglik = NaN, aic = NaN, ks = NaN, ks_p = NaN, ad = NaN, ppcc = NaN;
};

inline double KsP(double d, size_t n)
{
    double en = std::sqrt((double)(n)), l = (en + 0.12 + 0.11 / en) * d, s = 0;
    for(int j = 1; j <= 100; j++) { double t = 2 * std::pow(-1.0,j - 1) * std::exp(-2 * j * j * l * l); s += t; if(std::fabs(t) < 1e-12) break; }
    return std::max(0.0,std::min(1.0,s));
}

inline Goodness GoodnessOf(const Dist & d, std::vector<double> x)
{
    Goodness g;
    x.erase(std::remove_if(x.begin(),x.end(),[](double v){ return !std::isfinite(v); }),x.end());
    size_t n = x.size();
    if(!d.ok || n < 3) return g;
    std::sort(x.begin(),x.end());
    double ll = 0, dmax = 0, ad = 0;
    std::vector<double> u(n), z(n);
    for(size_t i = 0; i < n; i++)
    {
        ll += std::log(std::max(1e-300,Pdf(d,x[i])));
        u[i] = std::min(1 - 1e-12,std::max(1e-12,Cdf(d,x[i])));
        dmax = std::max({dmax,u[i] - (double)(i) / n,(i + 1.0) / n - u[i]});
    }
    for(size_t i = 0; i < n; i++) ad += (2.0 * i + 1) * (std::log(u[i]) + std::log(1 - u[n - 1 - i]));
    g.loglik = ll;
    g.aic = 2 * NParams(d.name) - 2 * ll;
    g.ks = dmax;
    g.ks_p = KsP(dmax,n);
    g.ad = -(double)(n) - ad / n;
    //(the correlation of the sorted values with the quantiles of the plotting positions of Gringorten)
    double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
    for(size_t i = 0; i < n; i++)
    {
        double q = Quantile(d,(i + 1 - 0.44) / (n + 0.12));
        if(!std::isfinite(q)) continue;
        sx += x[i]; sy += q; sxx += x[i] * x[i]; syy += q * q; sxy += x[i] * q;
    }
    double cv = n * sxy - sx * sy, va = (n * sxx - sx * sx) * (n * syy - sy * sy);
    g.ppcc = va > 0? cv / std::sqrt(va) : NaN;
    return g;
}

// --- return levels and confidence bounds -------------------------------------------------------------------------------

// the level of a return period (years): the quantile 1 - 1/T
inline double ReturnLevel(const Dist & d, double T) { return T > 1? Quantile(d,1 - 1 / T) : NaN; }
inline double ReturnPeriod(const Dist & d, double x) { double c = Cdf(d,x); return c < 1? 1 / (1 - c) : INFINITY; }

// bounds of return levels: samples drawn from the fitted distribution (as many as the values), fitted again
inline bool Bounds(const std::string & name, const std::vector<double> & x, const std::vector<double> & T, double conf, int samples, unsigned seed,
                   std::vector<double> & lo, std::vector<double> & hi, std::string & err)
{
    Dist d = Fit(name,x,err);
    if(!d.ok) return false;
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> U(1e-9,1 - 1e-9);
    std::vector<std::vector<double>> r(T.size());
    size_t n = 0;
    for(double v : x) if(std::isfinite(v)) n++;
    for(int s = 0; s < samples; s++)
    {
        std::vector<double> y(n);
        for(double & v : y) v = Quantile(d,U(rng));
        std::string e2;
        Dist b = Fit(name,y,e2);
        if(!b.ok) continue;
        for(size_t i = 0; i < T.size(); i++) { double q = ReturnLevel(b,T[i]); if(std::isfinite(q)) r[i].push_back(q); }
    }
    lo.assign(T.size(),NaN);
    hi.assign(T.size(),NaN);
    double a = (1 - conf) / 2;
    for(size_t i = 0; i < T.size(); i++)
    {
        std::vector<double> & v = r[i];
        if(v.size() < 10) continue;
        std::sort(v.begin(),v.end());
        lo[i] = v[(size_t)(std::floor(a * (v.size() - 1)))];
        hi[i] = v[(size_t)(std::ceil((1 - a) * (v.size() - 1)))];
    }
    return true;
}

// all distributions fitted and compared (the best first: the lowest AIC among those that fit)
struct Compared { Dist d; Goodness g; std::string err; };
inline std::vector<Compared> Compare(const std::vector<double> & x, const std::vector<std::string> & names)
{
    std::vector<Compared> c;
    for(const std::string & n : names)
    {
        Compared k;
        k.d = Fit(n,x,k.err);
        if(k.d.ok) k.g = GoodnessOf(k.d,x);
        c.push_back(k);
    }
    std::stable_sort(c.begin(),c.end(),[](const Compared & a, const Compared & b)
    {
        bool fa = a.d.ok && std::isfinite(a.g.aic), fb = b.d.ok && std::isfinite(b.g.aic);
        if(fa != fb) return fa;
        return fa && a.g.aic < b.g.aic;
    });
    return c;
}

// --- histograms of two variables --------------------------------------------------------------------------------------

// counts of pairs in nx x ny bins between the minima and maxima (rows: y from high to low, as a map)
inline std::vector<double> Histogram2D(const std::vector<double> & x, const std::vector<double> & y, int nx, int ny, double & x0, double & x1, double & y0, double & y1)
{
    std::vector<double> h((size_t)(nx) * ny,0.0);
    x0 = y0 = INFINITY; x1 = y1 = -INFINITY;
    for(size_t i = 0; i < x.size() && i < y.size(); i++) if(std::isfinite(x[i]) && std::isfinite(y[i])) { x0 = std::min(x0,x[i]); x1 = std::max(x1,x[i]); y0 = std::min(y0,y[i]); y1 = std::max(y1,y[i]); }
    if(!(x1 >= x0)) return h;
    if(x1 == x0) x1 = x0 + 1;
    if(y1 == y0) y1 = y0 + 1;
    for(size_t i = 0; i < x.size() && i < y.size(); i++)
    {
        if(!std::isfinite(x[i]) || !std::isfinite(y[i])) continue;
        int c = std::min(nx - 1,(int)((x[i] - x0) / (x1 - x0) * nx)), r = std::min(ny - 1,(int)((y[i] - y0) / (y1 - y0) * ny));
        h[(size_t)(ny - 1 - r) * nx + c] += 1;
    }
    return h;
}

} // namespace fhdist

#endif // FHDISTRIBUTIONS_H
