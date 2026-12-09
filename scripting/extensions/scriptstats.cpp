#include "scriptstats.h"
#include <cmath>
#include <algorithm>
#include <numeric>
#include <sstream>
#include <limits>
#include <atomic>
#include "../../external/angelscript/angelscript.h"
#include "../../external/angelscript/scriptarray.h"
#include "../../geospatial/map/map.h"
#include <Eigen/Dense>
#include "fhscriptcall.h"

// the tests of the statistics tool box (external/stats/stb_stats_impl.c)
extern "C"
{
    void stb_ttest(double * data1, int n1, double * data2, int n2, double * t, double * p);
    void stb_mann_whitney(double * data1, int n1, double * data2, int n2, double * U, double * p);
    void stb_anderson_darling(double * data, int n, double * A, double * p);
    double stb_kendall(double * x, double * y, int n, double * tau, double * z, double * prob);
}

namespace
{

// --- helpers ------------------------------------------------------------------------------------------------------------

const double NaN = std::numeric_limits<double>::quiet_NaN();

void Fail(const std::string & e)
{
    asIScriptContext * c = asGetActiveContext();
    if(c != nullptr)
    {
        c->SetException(e.c_str());
    }
}

CScriptArray * NewArray(const std::vector<double> & v)
{
    asIScriptContext * c = asGetActiveContext();
    asITypeInfo * ti = c->GetEngine()->GetTypeInfoByDecl("array<double>");
    CScriptArray * a = CScriptArray::Create(ti,(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++)
    {
        *(double *)(a->At((asUINT)(i))) = v[i];
    }
    return a;
}

double At(const CScriptArray * a, asUINT i)
{
    int t = a->GetElementTypeId();
    const void * p = a->At(i);
    switch(t)
    {
        case asTYPEID_DOUBLE: return *(const double *)(p);
        case asTYPEID_FLOAT: return *(const float *)(p);
        case asTYPEID_INT32: return *(const int32_t *)(p);
        case asTYPEID_INT64: return (double)(*(const int64_t *)(p));
        case asTYPEID_UINT32: return *(const uint32_t *)(p);
        default: return NaN;
    }
}

// the numbers (without missing values)
std::vector<double> Values(const CScriptArray * a)
{
    std::vector<double> v;
    if(a == nullptr)
    {
        return v;
    }
    v.reserve(a->GetSize());
    for(asUINT i = 0; i < a->GetSize(); i++)
    {
        double x = At(a,i);
        if(std::isfinite(x)) v.push_back(x);
    }
    return v;
}

std::vector<double> Values(const GeoMapf * m)
{
    std::vector<double> v;
    if(m == nullptr)
    {
        return v;
    }
    v.reserve((size_t)(m->nrRows()) * m->nrCols());
    for(int r = 0; r < m->nrRows(); r++)
    {
        for(int c = 0; c < m->nrCols(); c++)
        {
            float x = m->data[r][c];
            if(!pcr::isMV(x) && std::isfinite(x)) v.push_back(x);
        }
    }
    return v;
}

// pairs where both have a value
bool Pairs(const CScriptArray * a, const CScriptArray * b, std::vector<double> & x, std::vector<double> & y)
{
    x.clear();
    y.clear();
    if(a == nullptr || b == nullptr || a->GetSize() != b->GetSize())
    {
        Fail("The two arrays need the same number of values");
        return false;
    }
    for(asUINT i = 0; i < a->GetSize(); i++)
    {
        double u = At(a,i), w = At(b,i);
        if(std::isfinite(u) && std::isfinite(w))
        {
            x.push_back(u);
            y.push_back(w);
        }
    }
    return true;
}

bool Pairs(const GeoMapf * a, const GeoMapf * b, std::vector<double> & x, std::vector<double> & y)
{
    x.clear();
    y.clear();
    if(a == nullptr || b == nullptr || a->nrRows() != b->nrRows() || a->nrCols() != b->nrCols())
    {
        Fail("The two maps need the same number of rows and columns");
        return false;
    }
    for(int r = 0; r < a->nrRows(); r++)
    {
        for(int c = 0; c < a->nrCols(); c++)
        {
            float u = a->data[r][c], w = b->data[r][c];
            if(!pcr::isMV(u) && !pcr::isMV(w) && std::isfinite(u) && std::isfinite(w))
            {
                x.push_back(u);
                y.push_back(w);
            }
        }
    }
    return true;
}

// every k-th value so that at most n are left (for the tests that take long on many values)
void Thin(std::vector<double> & v, size_t n)
{
    if(v.size() <= n || n == 0)
    {
        return;
    }
    double k = (double)(v.size())/(double)(n);
    std::vector<double> o(n);
    for(size_t i = 0; i < n; i++) o[i] = v[(size_t)(i * k)];
    v.swap(o);
}

void Thin(std::vector<double> & x, std::vector<double> & y, size_t n)
{
    Thin(x,n);
    Thin(y,n);
}

double Mean(const std::vector<double> & v)
{
    if(v.empty()) return NaN;
    double s = 0.0;
    for(double x : v) s += x;
    return s/(double)(v.size());
}

double Variance(const std::vector<double> & v)
{
    if(v.size() < 2) return NaN;
    double m = Mean(v), s = 0.0;
    for(double x : v) s += (x - m) * (x - m);
    return s/(double)(v.size() - 1);
}

// percentile p (0 to 100) with linear interpolation between the sorted values
double PercentileOf(std::vector<double> & v, double p)
{
    if(v.empty()) return NaN;
    p = std::clamp(p,0.0,100.0);
    double h = (double)(v.size() - 1) * p/100.0;
    size_t lo = (size_t)(std::floor(h));
    size_t hi = std::min(v.size() - 1,lo + 1);
    std::nth_element(v.begin(),v.begin() + (long)(lo),v.end());
    double a = v[lo];
    if(hi == lo) return a;
    double b = *std::min_element(v.begin() + (long)(lo) + 1,v.end());
    return a + (b - a) * (h - (double)(lo));
}

double Pearson(const std::vector<double> & x, const std::vector<double> & y)
{
    if(x.size() < 2) return NaN;
    double mx = Mean(x), my = Mean(y), sxy = 0.0, sxx = 0.0, syy = 0.0;
    for(size_t i = 0; i < x.size(); i++)
    {
        sxy += (x[i] - mx) * (y[i] - my);
        sxx += (x[i] - mx) * (x[i] - mx);
        syy += (y[i] - my) * (y[i] - my);
    }
    return (sxx > 0.0 && syy > 0.0)? sxy/std::sqrt(sxx * syy) : NaN;
}

// ranks from 1, ties get their average rank
std::vector<double> Ranks(const std::vector<double> & v)
{
    std::vector<size_t> idx(v.size());
    std::iota(idx.begin(),idx.end(),0);
    std::sort(idx.begin(),idx.end(),[&v](size_t a, size_t b){ return v[a] < v[b]; });
    std::vector<double> r(v.size());
    size_t i = 0;
    while(i < idx.size())
    {
        size_t j = i;
        while(j + 1 < idx.size() && v[idx[j + 1]] == v[idx[i]]) j++;
        double rank = 0.5 * (double)(i + j) + 1.0;
        for(size_t k = i; k <= j; k++) r[idx[k]] = rank;
        i = j + 1;
    }
    return r;
}

// --- statistics of one set of numbers ------------------------------------------------------------------------------------

template<class T> double SCount(const T * a) { return (double)(Values(a).size()); }
template<class T> double SMean(const T * a) { return Mean(Values(a)); }
template<class T> double SVariance(const T * a) { return Variance(Values(a)); }
template<class T> double SStd(const T * a) { return std::sqrt(Variance(Values(a))); }
template<class T> double SSum(const T * a) { std::vector<double> v = Values(a); return std::accumulate(v.begin(),v.end(),0.0); }
template<class T> double SMin(const T * a) { std::vector<double> v = Values(a); return v.empty()? NaN : *std::min_element(v.begin(),v.end()); }
template<class T> double SMax(const T * a) { std::vector<double> v = Values(a); return v.empty()? NaN : *std::max_element(v.begin(),v.end()); }
template<class T> double SMedian(const T * a) { std::vector<double> v = Values(a); return PercentileOf(v,50.0); }
template<class T> double SPercentile(const T * a, double p) { std::vector<double> v = Values(a); return PercentileOf(v,p); }

template<class T> double SSkewness(const T * a)
{
    std::vector<double> v = Values(a);
    if(v.size() < 3) return NaN;
    double m = Mean(v), m2 = 0.0, m3 = 0.0;
    for(double x : v) { double d = x - m; m2 += d * d; m3 += d * d * d; }
    m2 /= (double)(v.size());
    m3 /= (double)(v.size());
    return m2 > 0.0? m3/std::pow(m2,1.5) : NaN;
}

template<class T> double SKurtosis(const T * a)
{
    std::vector<double> v = Values(a);
    if(v.size() < 4) return NaN;
    double m = Mean(v), m2 = 0.0, m4 = 0.0;
    for(double x : v) { double d = x - m; m2 += d * d; m4 += d * d * d * d; }
    m2 /= (double)(v.size());
    m4 /= (double)(v.size());
    return m2 > 0.0? m4/(m2 * m2) - 3.0 : NaN;
}

template<class T> CScriptArray * SQuartiles(const T * a)
{
    std::vector<double> v = Values(a);
    if(v.empty())
    {
        return NewArray({NaN,NaN,NaN,NaN,NaN});
    }
    std::sort(v.begin(),v.end());
    auto q = [&v](double p)
    {
        double h = (double)(v.size() - 1) * p;
        size_t lo = (size_t)(std::floor(h));
        size_t hi = std::min(v.size() - 1,lo + 1);
        return v[lo] + (v[hi] - v[lo]) * (h - (double)(lo));
    };
    return NewArray({v.front(),q(0.25),q(0.5),q(0.75),v.back()});
}

template<class T> std::string SDescribe(const T * a)
{
    std::vector<double> v = Values(a);
    std::ostringstream o;
    o.precision(6);
    if(v.empty())
    {
        return "no values";
    }
    std::vector<double> s = v;
    std::sort(s.begin(),s.end());
    auto q = [&s](double p)
    {
        double h = (double)(s.size() - 1) * p;
        size_t lo = (size_t)(std::floor(h));
        size_t hi = std::min(s.size() - 1,lo + 1);
        return s[lo] + (s[hi] - s[lo]) * (h - (double)(lo));
    };
    o << "count " << v.size() << ", mean " << Mean(v) << ", std " << std::sqrt(Variance(v))
      << ", min " << s.front() << ", 25% " << q(0.25) << ", median " << q(0.5) << ", 75% " << q(0.75) << ", max " << s.back();
    return o.str();
}

// the counts in bins between lo and hi (lo == hi: the range of the values)
template<class T> CScriptArray * SHistogram(const T * a, int bins, double lo, double hi)
{
    std::vector<double> v = Values(a);
    bins = std::clamp(bins,1,100000);
    std::vector<double> n((size_t)(bins),0.0);
    if(v.empty())
    {
        return NewArray(n);
    }
    if(!(hi > lo))
    {
        lo = *std::min_element(v.begin(),v.end());
        hi = *std::max_element(v.begin(),v.end());
        if(!(hi > lo)) hi = lo + 1.0;
    }
    double w = (hi - lo)/(double)(bins);
    for(double x : v)
    {
        if(x < lo || x > hi) continue;
        int b = std::min(bins - 1,(int)((x - lo)/w));
        n[(size_t)(b)] += 1.0;
    }
    return NewArray(n);
}

template<class T> CScriptArray * SHistogramEdges(const T * a, int bins, double lo, double hi)
{
    bins = std::clamp(bins,1,100000);
    if(!(hi > lo))
    {
        std::vector<double> v = Values(a);
        lo = v.empty()? 0.0 : *std::min_element(v.begin(),v.end());
        hi = v.empty()? 1.0 : *std::max_element(v.begin(),v.end());
        if(!(hi > lo)) hi = lo + 1.0;
    }
    std::vector<double> e((size_t)(bins) + 1);
    for(int i = 0; i <= bins; i++) e[(size_t)(i)] = lo + (hi - lo) * (double)(i)/(double)(bins);
    return NewArray(e);
}

// --- two sets of numbers ---------------------------------------------------------------------------------------------------

template<class T> double SCorrelation(const T * a, const T * b)
{
    std::vector<double> x, y;
    if(!Pairs(a,b,x,y)) return NaN;
    return Pearson(x,y);
}

template<class T> double SSpearman(const T * a, const T * b)
{
    std::vector<double> x, y;
    if(!Pairs(a,b,x,y)) return NaN;
    return Pearson(Ranks(x),Ranks(y));
}

// tau, z and p (at most 4000 pairs are used: the test compares every pair)
template<class T> CScriptArray * SKendall(const T * a, const T * b)
{
    std::vector<double> x, y;
    if(!Pairs(a,b,x,y) || x.size() < 3) return NewArray({NaN,NaN,NaN});
    Thin(x,y,4000);
    double tau = NaN, z = NaN, p = NaN;
    stb_kendall(x.data(),y.data(),(int)(x.size()),&tau,&z,&p);
    return NewArray({tau,z,p});
}

// intercept, slope and r of y = a + b x
template<class T> CScriptArray * SLinearFit(const T * a, const T * b)
{
    std::vector<double> x, y;
    if(!Pairs(a,b,x,y) || x.size() < 2) return NewArray({NaN,NaN,NaN});
    double mx = Mean(x), my = Mean(y), sxy = 0.0, sxx = 0.0;
    for(size_t i = 0; i < x.size(); i++)
    {
        sxy += (x[i] - mx) * (y[i] - my);
        sxx += (x[i] - mx) * (x[i] - mx);
    }
    double slope = sxx > 0.0? sxy/sxx : NaN;
    return NewArray({my - slope * mx,slope,Pearson(x,y)});
}

// the coefficients c0, c1, ... of y = c0 + c1 x + c2 x^2 + ...
template<class T> CScriptArray * SPolyFit(const T * a, const T * b, int degree)
{
    std::vector<double> x, y;
    degree = std::clamp(degree,0,12);
    if(!Pairs(a,b,x,y) || (int)(x.size()) <= degree)
    {
        Fail("A fit of degree " + std::to_string(degree) + " needs more than " + std::to_string(degree) + " values");
        return NewArray({});
    }
    //(x scaled to -1..1 for the accuracy, the coefficients back afterwards)
    double lo = *std::min_element(x.begin(),x.end()), hi = *std::max_element(x.begin(),x.end());
    double c = 0.5 * (lo + hi), s = hi > lo? 0.5 * (hi - lo) : 1.0;
    Eigen::MatrixXd A((Eigen::Index)(x.size()),degree + 1);
    Eigen::VectorXd Y((Eigen::Index)(x.size()));
    for(size_t i = 0; i < x.size(); i++)
    {
        double t = (x[i] - c)/s, p = 1.0;
        for(int d = 0; d <= degree; d++) { A((Eigen::Index)(i),d) = p; p *= t; }
        Y((Eigen::Index)(i)) = y[i];
    }
    Eigen::VectorXd k = A.colPivHouseholderQr().solve(Y);
    //sum k_d ((x - c)/s)^d as a polynomial in x
    std::vector<double> out((size_t)(degree) + 1,0.0);
    for(int d = 0; d <= degree; d++)
    {
        //(x - c)^d = sum_j binom(d,j) x^j (-c)^(d-j)
        double binom = 1.0;
        for(int j = 0; j <= d; j++)
        {
            if(j > 0) binom = binom * (double)(d - j + 1)/(double)(j);
            out[(size_t)(j)] += k(d)/std::pow(s,d) * binom * std::pow(-c,d - j);
        }
    }
    return NewArray(out);
}

double SPolyValue(const CScriptArray * coef, double x)
{
    double y = 0.0;
    if(coef == nullptr) return NaN;
    for(int i = (int)(coef->GetSize()) - 1; i >= 0; i--)
    {
        y = y * x + At(coef,(asUINT)(i));
    }
    return y;
}

// t and p of the difference of the means
template<class T> CScriptArray * STTest(const T * a, const T * b)
{
    std::vector<double> x = Values(a), y = Values(b);
    if(x.size() < 2 || y.size() < 2) return NewArray({NaN,NaN});
    double t = NaN, p = NaN;
    stb_ttest(x.data(),(int)(x.size()),y.data(),(int)(y.size()),&t,&p);
    return NewArray({t,p});
}

// U and p (whether the values of one are larger than of the other, without assuming a distribution)
template<class T> CScriptArray * SMannWhitney(const T * a, const T * b)
{
    std::vector<double> x = Values(a), y = Values(b);
    if(x.empty() || y.empty()) return NewArray({NaN,NaN});
    Thin(x,200000);
    Thin(y,200000);
    double U = NaN, p = NaN;
    stb_mann_whitney(x.data(),(int)(x.size()),y.data(),(int)(y.size()),&U,&p);
    return NewArray({U,p});
}

// Anderson-Darling: A and p (a small p: not normally distributed)
template<class T> CScriptArray * SNormality(const T * a)
{
    std::vector<double> x = Values(a);
    if(x.size() < 8) return NewArray({NaN,NaN});
    Thin(x,5000);
    double A = NaN, p = NaN;
    stb_anderson_darling(x.data(),(int)(x.size()),&A,&p);
    return NewArray({A,p});
}

// --- extremes -------------------------------------------------------------------------------------------------------------

// location and scale of the Gumbel distribution (maximum likelihood, from the moments when that does not converge)
bool Gumbel(std::vector<double> v, double & mu, double & sigma)
{
    mu = sigma = NaN;
    if(v.size() < 3) return false;
    double m = Mean(v), sd = std::sqrt(Variance(v));
    if(!(sd > 0.0)) return false;
    double s = std::sqrt(6.0) * sd/3.14159265358979323846;
    double mom_s = s, mom_mu = m - 0.5772156649 * s;
    for(double & x : v) x -= m;
    bool ok = false;
    for(int it = 0; it < 500; it++)
    {
        double num = 0.0, den = 0.0;
        for(double x : v) { double e = std::exp(-x/s); num += x * e; den += e; }
        double s2 = -num/den;
        if(!std::isfinite(s2) || s2 <= 0.0) break;
        if(std::fabs(s2 - s) < 1e-10 * sd) { s = s2; ok = true; break; }
        s = 0.5 * (s + s2);
    }
    if(ok)
    {
        double sum = 0.0;
        for(double x : v) sum += std::exp(-x/s);
        mu = m - s * std::log(sum/(double)(v.size()));
        sigma = s;
    }
    if(!ok || !std::isfinite(mu))
    {
        mu = mom_mu;
        sigma = mom_s;
    }
    return true;
}

double GumbelLevel(double mu, double sigma, double T)
{
    if(!(T > 1.0)) return NaN;
    return mu - sigma * std::log(-std::log(1.0 - 1.0/T));
}

CScriptArray * SGumbelFit(const CScriptArray * a)
{
    double mu, s;
    Gumbel(Values(a),mu,s);
    return NewArray({mu,s});
}

CScriptArray * SReturnLevels(const CScriptArray * annual_max, const CScriptArray * periods)
{
    double mu, s;
    std::vector<double> out;
    Gumbel(Values(annual_max),mu,s);
    for(double T : Values(periods)) out.push_back(GumbelLevel(mu,s,T));
    return NewArray(out);
}

CScriptArray * SMapValues(const GeoMapf * m, int max_count)
{
    std::vector<double> v = Values(m);
    if(max_count > 0) Thin(v,(size_t)(max_count));
    return NewArray(v);
}

// --- Matrix -----------------------------------------------------------------------------------------------------------------

class FHScriptMatrix
{
public:
    Eigen::MatrixXd m;

    FHScriptMatrix() = default;
    explicit FHScriptMatrix(const Eigen::MatrixXd & o) : m(o) {}

    void AddRef() { m_Refs++; }
    void Release() { if(--m_Refs == 0) delete this; }

private:
    std::atomic<int> m_Refs{1};
};

FHScriptMatrix * MatNew(const Eigen::MatrixXd & m) { return new FHScriptMatrix(m); }

FHScriptMatrix * MatF0() { return new FHScriptMatrix(); }

FHScriptMatrix * MatF1(int rows, int cols, double v)
{
    if(rows < 0 || cols < 0 || (double)(rows) * cols > 2.0e8)
    {
        Fail("A matrix of " + std::to_string(rows) + " x " + std::to_string(cols) + " can not be made");
        return new FHScriptMatrix();
    }
    return MatNew(Eigen::MatrixXd::Constant(rows,cols,v));
}

bool Same(const FHScriptMatrix * a, const FHScriptMatrix & b, const char * what)
{
    if(a->m.rows() != b.m.rows() || a->m.cols() != b.m.cols())
    {
        std::ostringstream o;
        o << what << ": the matrices are " << a->m.rows() << " x " << a->m.cols() << " and " << b.m.rows() << " x " << b.m.cols();
        Fail(o.str());
        return false;
    }
    return true;
}

int MatRows(const FHScriptMatrix * a) { return (int)(a->m.rows()); }
int MatCols(const FHScriptMatrix * a) { return (int)(a->m.cols()); }

bool InRange(const FHScriptMatrix * a, int r, int c)
{
    if(r < 0 || c < 0 || r >= a->m.rows() || c >= a->m.cols())
    {
        std::ostringstream o;
        o << "The element " << r << ", " << c << " is outside the matrix (" << a->m.rows() << " x " << a->m.cols() << ")";
        Fail(o.str());
        return false;
    }
    return true;
}

double MatGet(const FHScriptMatrix * a, int r, int c) { return InRange(a,r,c)? a->m(r,c) : NaN; }
void MatSet(FHScriptMatrix * a, int r, int c, double v) { if(InRange(a,r,c)) a->m(r,c) = v; }

double & MatIndex(FHScriptMatrix * a, int r, int c)
{
    static double dummy = 0.0;
    return InRange(a,r,c)? a->m(r,c) : dummy;
}

FHScriptMatrix * MatAdd(const FHScriptMatrix * a, const FHScriptMatrix & b) { return Same(a,b,"Adding")? MatNew(a->m + b.m) : MatNew(a->m); }
FHScriptMatrix * MatSub(const FHScriptMatrix * a, const FHScriptMatrix & b) { return Same(a,b,"Subtracting")? MatNew(a->m - b.m) : MatNew(a->m); }
FHScriptMatrix * MatAddS(const FHScriptMatrix * a, double s) { return MatNew((a->m.array() + s).matrix()); }
FHScriptMatrix * MatSubS(const FHScriptMatrix * a, double s) { return MatNew((a->m.array() - s).matrix()); }
FHScriptMatrix * MatMulS(const FHScriptMatrix * a, double s) { return MatNew(a->m * s); }
FHScriptMatrix * MatDivS(const FHScriptMatrix * a, double s) { return MatNew(a->m/s); }
FHScriptMatrix * MatNeg(const FHScriptMatrix * a) { return MatNew(-a->m); }

FHScriptMatrix * MatMul(const FHScriptMatrix * a, const FHScriptMatrix & b)
{
    if(a->m.cols() != b.m.rows())
    {
        std::ostringstream o;
        o << "Multiplying: the columns of the first (" << a->m.cols() << ") are not the rows of the second (" << b.m.rows() << ")";
        Fail(o.str());
        return MatNew(a->m);
    }
    return MatNew(a->m * b.m);
}

// element by element
FHScriptMatrix * MatTimes(const FHScriptMatrix * a, const FHScriptMatrix & b) { return Same(a,b,"Times")? MatNew(a->m.cwiseProduct(b.m)) : MatNew(a->m); }

FHScriptMatrix * MatTranspose(const FHScriptMatrix * a) { return MatNew(a->m.transpose()); }

bool Square(const FHScriptMatrix * a, const char * what)
{
    if(a->m.rows() != a->m.cols() || a->m.rows() == 0)
    {
        Fail(std::string(what) + " needs a square matrix (this one is " + std::to_string(a->m.rows()) + " x " + std::to_string(a->m.cols()) + ")");
        return false;
    }
    return true;
}

FHScriptMatrix * MatInverse(const FHScriptMatrix * a)
{
    if(!Square(a,"The inverse"))
    {
        return MatNew(a->m);
    }
    Eigen::FullPivLU<Eigen::MatrixXd> lu(a->m);
    if(!lu.isInvertible())
    {
        Fail("The matrix has no inverse (it is singular); PseudoInverse() gives the closest");
        return MatNew(a->m);
    }
    return MatNew(lu.inverse());
}

FHScriptMatrix * MatPseudoInverse(const FHScriptMatrix * a)
{
    return MatNew(a->m.completeOrthogonalDecomposition().pseudoInverse());
}

double MatDeterminant(const FHScriptMatrix * a) { return Square(a,"The determinant")? a->m.determinant() : NaN; }
double MatTrace(const FHScriptMatrix * a) { return a->m.trace(); }
double MatNorm(const FHScriptMatrix * a) { return a->m.norm(); }
double MatSum(const FHScriptMatrix * a) { return a->m.sum(); }
int MatRank(const FHScriptMatrix * a) { return (int)(a->m.colPivHouseholderQr().rank()); }

// x of a x = b (least squares when there are more rows than columns)
FHScriptMatrix * MatSolve(const FHScriptMatrix * a, const FHScriptMatrix & b)
{
    if(a->m.rows() != b.m.rows())
    {
        Fail("Solve: the matrix has " + std::to_string(a->m.rows()) + " rows, the right side " + std::to_string(b.m.rows()));
        return MatNew(b.m);
    }
    return MatNew(a->m.colPivHouseholderQr().solve(b.m));
}

bool Symmetric(const FHScriptMatrix * a)
{
    return a->m.rows() == a->m.cols() && (a->m - a->m.transpose()).cwiseAbs().maxCoeff() <= 1e-10 * std::max(1.0,a->m.cwiseAbs().maxCoeff());
}

// the eigenvalues (real parts; of a symmetric matrix all are real), from small to large
CScriptArray * MatEigenvalues(const FHScriptMatrix * a)
{
    std::vector<double> v;
    if(!Square(a,"Eigenvalues"))
    {
        return NewArray(v);
    }
    if(Symmetric(a))
    {
        Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(a->m,Eigen::EigenvaluesOnly);
        for(Eigen::Index i = 0; i < es.eigenvalues().size(); i++) v.push_back(es.eigenvalues()(i));
    }else
    {
        Eigen::EigenSolver<Eigen::MatrixXd> es(a->m,false);
        for(Eigen::Index i = 0; i < es.eigenvalues().size(); i++) v.push_back(es.eigenvalues()(i).real());
        std::sort(v.begin(),v.end());
    }
    return NewArray(v);
}

// the eigenvectors as columns, in the order of Eigenvalues (symmetric matrices)
FHScriptMatrix * MatEigenvectors(const FHScriptMatrix * a)
{
    if(!Square(a,"Eigenvectors"))
    {
        return MatNew(a->m);
    }
    if(!Symmetric(a))
    {
        Fail("Eigenvectors needs a symmetric matrix (the eigenvectors of others can be complex)");
        return MatNew(a->m);
    }
    Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(a->m);
    return MatNew(es.eigenvectors());
}

CScriptArray * MatSingularValues(const FHScriptMatrix * a)
{
    Eigen::JacobiSVD<Eigen::MatrixXd> svd(a->m);
    std::vector<double> v;
    for(Eigen::Index i = 0; i < svd.singularValues().size(); i++) v.push_back(svd.singularValues()(i));
    return NewArray(v);
}

FHScriptMatrix * MatRow(const FHScriptMatrix * a, int r)
{
    if(!InRange(a,r,0)) return MatNew(Eigen::MatrixXd());
    return MatNew(a->m.row(r));
}

FHScriptMatrix * MatCol(const FHScriptMatrix * a, int c)
{
    if(!InRange(a,0,c)) return MatNew(Eigen::MatrixXd());
    return MatNew(a->m.col(c));
}

FHScriptMatrix * MatBlock(const FHScriptMatrix * a, int r, int c, int nr, int nc)
{
    if(nr <= 0 || nc <= 0 || !InRange(a,r,c) || !InRange(a,r + nr - 1,c + nc - 1)) return MatNew(Eigen::MatrixXd());
    return MatNew(a->m.block(r,c,nr,nc));
}

std::string MatToString(const FHScriptMatrix * a)
{
    std::ostringstream o;
    o.precision(6);
    o << a->m.rows() << " x " << a->m.cols();
    if(a->m.rows() > 0 && a->m.cols() > 0)
    {
        o << "\n";
        Eigen::Index nr = std::min<Eigen::Index>(a->m.rows(),20), nc = std::min<Eigen::Index>(a->m.cols(),12);
        for(Eigen::Index r = 0; r < nr; r++)
        {
            for(Eigen::Index c = 0; c < nc; c++) o << (c > 0? "\t" : "") << a->m(r,c);
            if(nc < a->m.cols()) o << "\t...";
            o << "\n";
        }
        if(nr < a->m.rows()) o << "...\n";
    }
    return o.str();
}

// the elements row after row
CScriptArray * MatToArray(const FHScriptMatrix * a)
{
    std::vector<double> v;
    v.reserve((size_t)(a->m.size()));
    for(Eigen::Index r = 0; r < a->m.rows(); r++)
    {
        for(Eigen::Index c = 0; c < a->m.cols(); c++) v.push_back(a->m(r,c));
    }
    return NewArray(v);
}

FHScriptMatrix * MatIdentity(int n) { return MatNew(Eigen::MatrixXd::Identity(std::max(0,n),std::max(0,n))); }

FHScriptMatrix * MatFromArray(const CScriptArray * a, int rows, int cols)
{
    if(a == nullptr || rows < 0 || cols < 0 || (asUINT)(rows * cols) != a->GetSize())
    {
        Fail("MatrixFromArray: " + std::to_string(rows) + " x " + std::to_string(cols) + " needs " + std::to_string(rows * cols) + " values, the array has " + std::to_string(a == nullptr? 0 : a->GetSize()));
        return MatNew(Eigen::MatrixXd());
    }
    Eigen::MatrixXd m(rows,cols);
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++) m(r,c) = At(a,(asUINT)(r * cols + c));
    }
    return MatNew(m);
}

// the cells of a map (missing values become NaN)
FHScriptMatrix * MatFromMap(const GeoMapf * map)
{
    Eigen::MatrixXd m(map->nrRows(),map->nrCols());
    for(int r = 0; r < map->nrRows(); r++)
    {
        for(int c = 0; c < map->nrCols(); c++)
        {
            float v = map->data[r][c];
            m(r,c) = pcr::isMV(v)? NaN : (double)(v);
        }
    }
    return MatNew(m);
}

// a map on the grid of another map (NaN becomes a missing value)
GeoMapf * MatToMap(const FHScriptMatrix * a, const GeoMapf * grid)
{
    GeoMapf * map = grid->GetCopy();
    if(a->m.rows() != grid->nrRows() || a->m.cols() != grid->nrCols())
    {
        std::ostringstream o;
        o << "MatrixToMap: the matrix is " << a->m.rows() << " x " << a->m.cols() << ", the map " << grid->nrRows() << " x " << grid->nrCols();
        Fail(o.str());
        return map;
    }
    for(int r = 0; r < map->nrRows(); r++)
    {
        for(int c = 0; c < map->nrCols(); c++)
        {
            double v = a->m(r,c);
            if(std::isfinite(v)) map->data[r][c] = (float)(v);
            else pcr::setMV(map->data[r][c]);
        }
    }
    return map;
}

// the covariance of the columns (variables) over the rows (samples)
FHScriptMatrix * MatCovariance(const FHScriptMatrix * a)
{
    if(a->m.rows() < 2)
    {
        Fail("Covariance needs at least two rows");
        return MatNew(Eigen::MatrixXd());
    }
    Eigen::MatrixXd c = a->m.rowwise() - a->m.colwise().mean();
    return MatNew((c.transpose() * c)/(double)(a->m.rows() - 1));
}

std::vector<FHScriptStatsDoc> & Docs()
{
    static std::vector<FHScriptStatsDoc> d;
    return d;
}

} // namespace

const std::vector<FHScriptStatsDoc> & ScriptStatsDocs()
{
    return Docs();
}

void ScriptStatsAddDoc(const FHScriptStatsDoc & d)
{
    Docs().push_back(d);
}

void RegisterScriptStats(asIScriptEngine * engine)
{
    std::vector<FHScriptStatsDoc> & docs = Docs();
    docs.clear();
    auto reg = [engine, &docs](const std::string & decl, const asSFuncPtr & f, const char * cat, const char * desc)
    {
        int r = engine->RegisterGlobalFunction(decl.c_str(),f,FH_SCRIPT_CONV_CDECL);
        if(r >= 0)
        {
            docs.push_back({decl,cat,desc});
        }
    };
    using A = CScriptArray;
    using M = GeoMapf;
    const char * cs = "Statistics";
    const char * cl = "Linear algebra";

    //one set of numbers: an array, or the cells of a map that have a value
    for(int k = 0; k < 2; k++)
    {
        std::string t = k == 0? "const array<double> &in values" : "const Map &in map";
        #define FH_ONE(NAME, FUNC, DESC) \
            if(k == 0) reg("double " NAME "(" + t + ")",FH_SCRIPT_PTR_FUNCTIONPR(FUNC<A>,(const A *),double),cs,DESC); \
            else reg("double " NAME "(" + t + ")",FH_SCRIPT_PTR_FUNCTIONPR(FUNC<M>,(const M *),double),cs,DESC);
        FH_ONE("StatCount",SCount,"The number of values (cells with a value).")
        FH_ONE("StatMean",SMean,"The mean.")
        FH_ONE("StatStd",SStd,"The standard deviation (of a sample, n - 1).")
        FH_ONE("StatVariance",SVariance,"The variance (of a sample, n - 1).")
        FH_ONE("StatSum",SSum,"The sum.")
        FH_ONE("StatMin",SMin,"The smallest value.")
        FH_ONE("StatMax",SMax,"The largest value.")
        FH_ONE("StatMedian",SMedian,"The median.")
        FH_ONE("StatSkewness",SSkewness,"The skewness (0 for a symmetric distribution).")
        FH_ONE("StatKurtosis",SKurtosis,"The excess kurtosis (0 for a normal distribution).")
        #undef FH_ONE
        if(k == 0)
        {
            reg("double StatPercentile(" + t + ", double percent)",FH_SCRIPT_PTR_FUNCTIONPR(SPercentile<A>,(const A *,double),double),cs,"The value below which the given percentage of the values lies (0 to 100), interpolated.");
            reg("array<double>@ StatQuartiles(" + t + ")",FH_SCRIPT_PTR_FUNCTIONPR(SQuartiles<A>,(const A *),A *),cs,"Minimum, first quartile, median, third quartile and maximum.");
            reg("string StatDescribe(" + t + ")",FH_SCRIPT_PTR_FUNCTIONPR(SDescribe<A>,(const A *),std::string),cs,"A summary as text: count, mean, standard deviation, minimum, quartiles and maximum.");
            reg("array<double>@ StatHistogram(" + t + ", int bins = 20, double min = 0, double max = 0)",FH_SCRIPT_PTR_FUNCTIONPR(SHistogram<A>,(const A *,int,double,double),A *),cs,"The number of values in each of the bins between min and max (min = max: the range of the values).");
            reg("array<double>@ StatHistogramEdges(" + t + ", int bins = 20, double min = 0, double max = 0)",FH_SCRIPT_PTR_FUNCTIONPR(SHistogramEdges<A>,(const A *,int,double,double),A *),cs,"The edges of the bins of StatHistogram (bins + 1 values).");
            reg("array<double>@ StatNormality(" + t + ")",FH_SCRIPT_PTR_FUNCTIONPR(SNormality<A>,(const A *),A *),cs,"Anderson-Darling test: A and p (a small p, below 0.05, means the values are not normally distributed). At most 5000 values are used.");
        }else
        {
            reg("double StatPercentile(" + t + ", double percent)",FH_SCRIPT_PTR_FUNCTIONPR(SPercentile<M>,(const M *,double),double),cs,"The value below which the given percentage of the cells lies (0 to 100), interpolated.");
            reg("array<double>@ StatQuartiles(" + t + ")",FH_SCRIPT_PTR_FUNCTIONPR(SQuartiles<M>,(const M *),A *),cs,"Minimum, first quartile, median, third quartile and maximum of the cells.");
            reg("string StatDescribe(" + t + ")",FH_SCRIPT_PTR_FUNCTIONPR(SDescribe<M>,(const M *),std::string),cs,"A summary of the cells as text: count, mean, standard deviation, minimum, quartiles and maximum.");
            reg("array<double>@ StatHistogram(" + t + ", int bins = 20, double min = 0, double max = 0)",FH_SCRIPT_PTR_FUNCTIONPR(SHistogram<M>,(const M *,int,double,double),A *),cs,"The number of cells in each of the bins between min and max (min = max: the range of the values).");
            reg("array<double>@ StatHistogramEdges(" + t + ", int bins = 20, double min = 0, double max = 0)",FH_SCRIPT_PTR_FUNCTIONPR(SHistogramEdges<M>,(const M *,int,double,double),A *),cs,"The edges of the bins of StatHistogram (bins + 1 values).");
            reg("array<double>@ StatNormality(" + t + ")",FH_SCRIPT_PTR_FUNCTIONPR(SNormality<M>,(const M *),A *),cs,"Anderson-Darling test of the cells: A and p (a small p means not normally distributed). At most 5000 cells are used.");
        }
    }

    //two sets: arrays of the same length, or maps of the same size (the cells where both have a value)
    for(int k = 0; k < 2; k++)
    {
        std::string t = k == 0? "const array<double> &in x, const array<double> &in y" : "const Map &in x, const Map &in y";
        #define FH_TWO(RET, NAME, FUNC, RT, DESC) \
            if(k == 0) reg(RET " " NAME "(" + t + ")",FH_SCRIPT_PTR_FUNCTIONPR(FUNC<A>,(const A *,const A *),RT),cs,DESC); \
            else reg(RET " " NAME "(" + t + ")",FH_SCRIPT_PTR_FUNCTIONPR(FUNC<M>,(const M *,const M *),RT),cs,DESC);
        FH_TWO("double","StatCorrelation",SCorrelation,double,"Pearson correlation coefficient (-1 to 1).")
        FH_TWO("double","StatSpearman",SSpearman,double,"Spearman rank correlation (-1 to 1; also for relations that are not straight lines).")
        FH_TWO("array<double>@","StatKendall",SKendall,A *,"Kendall rank correlation: tau, z and p (at most 4000 pairs are used).")
        FH_TWO("array<double>@","StatLinearFit",SLinearFit,A *,"The straight line y = a + b x through the values: a, b and the correlation r.")
        FH_TWO("array<double>@","StatTTest",STTest,A *,"t-test of the difference of the means of x and y: t and p (a small p: the means differ).")
        FH_TWO("array<double>@","StatMannWhitney",SMannWhitney,A *,"Mann-Whitney U test (whether the values of one tend to be larger, without assuming a distribution): U and p.")
        #undef FH_TWO
        if(k == 0) reg("array<double>@ StatPolyFit(" + t + ", int degree = 2)",FH_SCRIPT_PTR_FUNCTIONPR(SPolyFit<A>,(const A *,const A *,int),A *),cs,"The polynomial y = c0 + c1 x + c2 x^2 + ... through the values (least squares): c0, c1, ...");
        else reg("array<double>@ StatPolyFit(" + t + ", int degree = 2)",FH_SCRIPT_PTR_FUNCTIONPR(SPolyFit<M>,(const M *,const M *,int),A *),cs,"The polynomial y = c0 + c1 x + c2 x^2 + ... through the cells (least squares): c0, c1, ...");
    }
    reg("double StatPolyValue(const array<double> &in coefficients, double x)",FH_SCRIPT_PTR_FUNCTION(SPolyValue),cs,"The value of a polynomial (coefficients c0, c1, ... as from StatPolyFit) at x.");
    reg("array<double>@ StatGumbelFit(const array<double> &in annual_maxima)",FH_SCRIPT_PTR_FUNCTION(SGumbelFit),cs,"Fits the Gumbel distribution of extremes to yearly maxima: location and scale.");
    reg("double StatGumbelLevel(double location, double scale, double return_period)",FH_SCRIPT_PTR_FUNCTION(GumbelLevel),cs,"The value that is reached once in the return period (years) on average, from a Gumbel fit.");
    reg("array<double>@ StatReturnLevels(const array<double> &in annual_maxima, const array<double> &in return_periods)",FH_SCRIPT_PTR_FUNCTION(SReturnLevels),cs,"The levels for return periods (years) from yearly maxima (Gumbel fit).");
    reg("array<double>@ MapValues(const Map &in map, int max_count = 0)",FH_SCRIPT_PTR_FUNCTION(SMapValues),cs,"The values of the cells that have one, row after row (max_count > 0: evenly thinned to at most that many).");

    //Matrix
    int r = engine->RegisterObjectType("Matrix",0,asOBJ_REF);
    if(r < 0)
    {
        return;
    }
    engine->RegisterObjectBehaviour("Matrix",asBEHAVE_FACTORY,"Matrix@ f()",FH_SCRIPT_FUNCTION(MatF0));
    engine->RegisterObjectBehaviour("Matrix",asBEHAVE_FACTORY,"Matrix@ f(int rows, int cols, double value = 0)",FH_SCRIPT_FUNCTION(MatF1));
    engine->RegisterObjectBehaviour("Matrix",asBEHAVE_ADDREF,"void f()",FH_SCRIPT_METHOD(FHScriptMatrix,AddRef));
    engine->RegisterObjectBehaviour("Matrix",asBEHAVE_RELEASE,"void f()",FH_SCRIPT_METHOD(FHScriptMatrix,Release));
    docs.push_back({"Matrix(int rows, int cols, double value = 0)",cl,"A matrix of numbers. m[r, c] or Get/Set for elements (from 0); + - * with matrices and numbers; Times for element by element."});
    auto met = [engine, &docs, cl](const char * decl, const asSFuncPtr & f, const char * desc)
    {
        int rr = engine->RegisterObjectMethod("Matrix",decl,f,FH_SCRIPT_CONV_OBJFIRST);
        if(rr >= 0 && desc != nullptr)
        {
            docs.push_back({std::string("Matrix.") + decl,cl,desc});
        }
    };
    met("int Rows() const",FH_SCRIPT_PTR_OBJFIRST(MatRows),"The number of rows.");
    met("int Cols() const",FH_SCRIPT_PTR_OBJFIRST(MatCols),"The number of columns.");
    met("double Get(int row, int col) const",FH_SCRIPT_PTR_OBJFIRST(MatGet),"An element (from 0).");
    met("void Set(int row, int col, double value)",FH_SCRIPT_PTR_OBJFIRST(MatSet),"Sets an element (from 0).");
    met("double & opIndex(int row, int col)",FH_SCRIPT_PTR_OBJFIRST(MatIndex),nullptr);
    met("Matrix@ opAdd(const Matrix &in) const",FH_SCRIPT_PTR_OBJFIRST(MatAdd),nullptr);
    met("Matrix@ opSub(const Matrix &in) const",FH_SCRIPT_PTR_OBJFIRST(MatSub),nullptr);
    met("Matrix@ opMul(const Matrix &in) const",FH_SCRIPT_PTR_OBJFIRST(MatMul),nullptr);
    met("Matrix@ opAdd(double) const",FH_SCRIPT_PTR_OBJFIRST(MatAddS),nullptr);
    met("Matrix@ opAdd_r(double) const",FH_SCRIPT_PTR_OBJFIRST(MatAddS),nullptr);
    met("Matrix@ opSub(double) const",FH_SCRIPT_PTR_OBJFIRST(MatSubS),nullptr);
    met("Matrix@ opMul(double) const",FH_SCRIPT_PTR_OBJFIRST(MatMulS),nullptr);
    met("Matrix@ opMul_r(double) const",FH_SCRIPT_PTR_OBJFIRST(MatMulS),nullptr);
    met("Matrix@ opDiv(double) const",FH_SCRIPT_PTR_OBJFIRST(MatDivS),nullptr);
    met("Matrix@ opNeg() const",FH_SCRIPT_PTR_OBJFIRST(MatNeg),nullptr);
    met("Matrix@ Times(const Matrix &in other) const",FH_SCRIPT_PTR_OBJFIRST(MatTimes),"Element by element product.");
    met("Matrix@ Transpose() const",FH_SCRIPT_PTR_OBJFIRST(MatTranspose),"Rows become columns.");
    met("Matrix@ Inverse() const",FH_SCRIPT_PTR_OBJFIRST(MatInverse),"The inverse of a square matrix (an error when it is singular).");
    met("Matrix@ PseudoInverse() const",FH_SCRIPT_PTR_OBJFIRST(MatPseudoInverse),"The Moore-Penrose pseudo inverse (any matrix).");
    met("double Determinant() const",FH_SCRIPT_PTR_OBJFIRST(MatDeterminant),"The determinant of a square matrix.");
    met("double Trace() const",FH_SCRIPT_PTR_OBJFIRST(MatTrace),"The sum of the diagonal.");
    met("double Norm() const",FH_SCRIPT_PTR_OBJFIRST(MatNorm),"The Frobenius norm (square root of the sum of squares).");
    met("double Sum() const",FH_SCRIPT_PTR_OBJFIRST(MatSum),"The sum of the elements.");
    met("int Rank() const",FH_SCRIPT_PTR_OBJFIRST(MatRank),"The rank.");
    met("Matrix@ Solve(const Matrix &in b) const",FH_SCRIPT_PTR_OBJFIRST(MatSolve),"x of A x = b; least squares when A has more rows than columns.");
    met("array<double>@ Eigenvalues() const",FH_SCRIPT_PTR_OBJFIRST(MatEigenvalues),"The eigenvalues from small to large (real parts; all are real for a symmetric matrix).");
    met("Matrix@ Eigenvectors() const",FH_SCRIPT_PTR_OBJFIRST(MatEigenvectors),"The eigenvectors of a symmetric matrix as columns, in the order of Eigenvalues.");
    met("array<double>@ SingularValues() const",FH_SCRIPT_PTR_OBJFIRST(MatSingularValues),"The singular values from large to small.");
    met("Matrix@ Row(int row) const",FH_SCRIPT_PTR_OBJFIRST(MatRow),"One row as a 1 x n matrix.");
    met("Matrix@ Col(int col) const",FH_SCRIPT_PTR_OBJFIRST(MatCol),"One column as an n x 1 matrix.");
    met("Matrix@ Block(int row, int col, int rows, int cols) const",FH_SCRIPT_PTR_OBJFIRST(MatBlock),"A part of the matrix.");
    met("Matrix@ Covariance() const",FH_SCRIPT_PTR_OBJFIRST(MatCovariance),"The covariance of the columns (variables) over the rows (samples).");
    met("string ToString() const",FH_SCRIPT_PTR_OBJFIRST(MatToString),"The matrix as text (the first 20 rows and 12 columns).");
    met("array<double>@ ToArray() const",FH_SCRIPT_PTR_OBJFIRST(MatToArray),"The elements row after row.");
    reg("Matrix@ Identity(int n)",FH_SCRIPT_PTR_FUNCTION(MatIdentity),cl,"The n x n identity matrix.");
    reg("Matrix@ MatrixFromArray(const array<double> &in values, int rows, int cols)",FH_SCRIPT_PTR_FUNCTION(MatFromArray),cl,"A matrix from values row after row.");
    reg("Matrix@ MatrixFromMap(const Map &in map)",FH_SCRIPT_PTR_FUNCTION(MatFromMap),cl,"The cells of a map as a matrix (rows x columns; missing values become NaN).");
    reg("Map@ MatrixToMap(const Matrix &in m, const Map &in grid)",FH_SCRIPT_PTR_FUNCTION(MatToMap),cl,"A map on the grid of another map from a matrix of the same size (NaN becomes a missing value).");
}
