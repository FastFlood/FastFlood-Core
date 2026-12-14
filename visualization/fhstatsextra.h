#ifndef FHSTATSEXTRA_H
#define FHSTATSEXTRA_H

/*
 * Script functions and a tool for distributions and return periods (fhdistributions.h) and data assimilation
 * (fhassim.h): DistFit, DistCdf, DistPdf, DistQuantile, DistReturnLevels (with bounds), DistReturnPeriod, DistCompare,
 * ReturnLevelMap, ReturnPeriodMap, StatHistogram2D, Histogram2DMap; EnKFUpdate, EnKFUpdateMaps, EsMdaFit,
 * KalmanSmooth, ParticleWeights, ParticleResample. The tool FrequencyAnalysis compares distributions for a series and
 * draws the return levels.
 */

#include <string>
#include <vector>
#include <sstream>
#include <fstream>
#include <random>
#include "fhunicode.h"
#include "fhdistributions.h"
#include "fhassim.h"
#include "fhgisanalysis.h"
#include "fhparallel.h"
#include "fhstatstools.h"
#include "fhscriptcall.h"

namespace fhstx
{

inline std::vector<double> D(const CScriptArray * a)
{
    std::vector<double> v;
    if(a == nullptr) return v;
    for(asUINT i = 0; i < a->GetSize(); i++) v.push_back(*(const double *)(a->At(i)));
    return v;
}
inline CScriptArray * DA(const std::vector<double> & v)
{
    asIScriptContext * ctx = asGetActiveContext();
    if(ctx == nullptr) return nullptr;
    CScriptArray * a = CScriptArray::Create(ctx->GetEngine()->GetTypeInfoByDecl("array<double>"),(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(double *)(a->At((asUINT)(i))) = v[i];
    return a;
}
inline CScriptArray * IA(const std::vector<int> & v)
{
    asIScriptContext * ctx = asGetActiveContext();
    if(ctx == nullptr) return nullptr;
    CScriptArray * a = CScriptArray::Create(ctx->GetEngine()->GetTypeInfoByDecl("array<int>"),(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(int *)(a->At((asUINT)(i))) = v[i];
    return a;
}
inline std::string L(std::string s) { for(char & c : s) c = (char)(std::tolower((unsigned char)(c))); return s; }

inline bool DistOf(const std::string & name, const std::vector<double> & p, fhdist::Dist & d)
{
    d.name = L(name);
    d.p = p;
    if(fhdist::NParams(d.name) != (int)(p.size()) || fhdist::Names(d.name).empty()) { ScriptSetException("The " + name + " distribution has the parameters " + fhdist::Names(d.name) + " (see DistFit)"); return false; }
    d.ok = true;
    return true;
}
inline fhdist::Dist Fitted(const std::string & name, const CScriptArray * values)
{
    std::string err;
    fhdist::Dist d = fhdist::Fit(L(name),D(values),err);
    if(!d.ok) ScriptSetException(err);
    return d;
}
inline std::vector<std::string> NamesOf(const std::string & list)
{
    std::vector<std::string> v;
    std::stringstream ss(L(list));
    std::string s;
    while(std::getline(ss,s,',')) { s.erase(0,s.find_first_not_of(" ")); s.erase(s.find_last_not_of(" ") + 1); if(!s.empty()) v.push_back(s); }
    return v.empty() || (v.size() == 1 && v[0] == "all")? fhdist::All() : v;
}

// --- distributions ----------------------------------------------------------------------------------------------------

inline CScriptArray * DistFit(const std::string & name, const CScriptArray * values) { fhdist::Dist d = Fitted(name,values); return d.ok? DA(d.p) : nullptr; }
inline double DistCdf(const std::string & name, const CScriptArray * p, double x) { fhdist::Dist d; return DistOf(name,D(p),d)? fhdist::Cdf(d,x) : fhdist::NaN; }
inline double DistPdf(const std::string & name, const CScriptArray * p, double x) { fhdist::Dist d; return DistOf(name,D(p),d)? fhdist::Pdf(d,x) : fhdist::NaN; }
inline double DistQuantile(const std::string & name, const CScriptArray * p, double q) { fhdist::Dist d; return DistOf(name,D(p),d)? fhdist::Quantile(d,q) : fhdist::NaN; }
inline CScriptArray * DistReturnLevels(const std::string & name, const CScriptArray * values, const CScriptArray * periods)
{
    fhdist::Dist d = Fitted(name,values);
    if(!d.ok) return nullptr;
    std::vector<double> r;
    for(double T : D(periods)) r.push_back(fhdist::ReturnLevel(d,T));
    return DA(r);
}
inline CScriptArray * DistReturnLevelBounds(const std::string & name, const CScriptArray * values, const CScriptArray * periods, double conf, int samples)
{
    std::vector<double> lo, hi;
    std::string err;
    if(!fhdist::Bounds(L(name),D(values),D(periods),std::max(0.01,std::min(0.999,conf)),std::max(50,std::min(100000,samples)),1,lo,hi,err)) { ScriptSetException(err); return nullptr; }
    lo.insert(lo.end(),hi.begin(),hi.end());
    return DA(lo);
}
inline double DistReturnPeriod(const std::string & name, const CScriptArray * values, double level) { fhdist::Dist d = Fitted(name,values); return d.ok? fhdist::ReturnPeriod(d,level) : fhdist::NaN; }

// a table (CSV) of the distributions that fit, best first: name, parameters, loglik, aic, ks, ks_p, ad, ppcc
inline std::string CompareText(const std::vector<double> & x, const std::vector<std::string> & names)
{
    std::ostringstream o;
    o << "distribution,parameters,loglik,aic,ks,ks_p,ad,ppcc\n";
    for(const fhdist::Compared & c : fhdist::Compare(x,names))
    {
        if(!c.d.ok) { o << c.d.name << ",\"" << c.err << "\",,,,,,\n"; continue; }
        o << c.d.name << ",\"";
        for(size_t i = 0; i < c.d.p.size(); i++) o << (i? " " : "") << c.d.p[i];
        o << "\"," << c.g.loglik << "," << c.g.aic << "," << c.g.ks << "," << c.g.ks_p << "," << c.g.ad << "," << c.g.ppcc << "\n";
    }
    return o.str();
}
inline std::string DistCompare(const CScriptArray * values, const std::string & names) { return CompareText(D(values),NamesOf(names)); }
inline std::string DistBest(const CScriptArray * values, const std::string & names)
{
    std::vector<fhdist::Compared> c = fhdist::Compare(D(values),NamesOf(names));
    if(c.empty() || !c[0].d.ok) { ScriptSetException("No distribution fits these values"); return ""; }
    return c[0].d.name;
}

// per cell of a series of maps (yearly maxima): the level of a return period, or the return period of a level
inline GeoMapf * PerCell(const std::string & name, const CScriptArray * maxima, const std::function<double(const fhdist::Dist &, int, int)> & f)
{
    std::vector<const GeoMapf *> m = fhgisapi::Maps(maxima);
    if(m.size() < 3) { ScriptSetException("At least 3 maps of maxima"); return nullptr; }
    for(const GeoMapf * x : m) if(x == nullptr || x->nrRows() != m[0]->nrRows() || x->nrCols() != m[0]->nrCols()) { ScriptSetException("The maps need the same rows and columns"); return nullptr; }
    GeoMapf * o = m[0]->GetCopy0();
    int R = o->nrRows(), C = o->nrCols();
    std::string nm = L(name);
    std::atomic<bool> bad{false};
    #pragma omp parallel for schedule(monotonic:dynamic,8)
    for(int r = 0; r < R; r++)
    {
        std::vector<double> v;
        for(int c = 0; c < C; c++)
        {
            v.clear();
            for(const GeoMapf * x : m) { float a = x->data[r][c]; if(!pcr::isMV(a) && std::isfinite(a)) v.push_back(a); }
            pcr::setMV(o->data[r][c]);
            if(v.size() < 3) continue;
            std::string err;
            fhdist::Dist d = fhdist::Fit(nm,v,err);
            if(!d.ok) { if(fhdist::Names(nm).empty()) bad = true; continue; }
            double y = f(d,r,c);
            if(std::isfinite(y)) o->data[r][c] = (float)(y);
        }
    }
    if(bad) { delete o; ScriptSetException("No distribution " + name); return nullptr; }
    return o;
}
inline GeoMapf * ReturnLevelMap(const std::string & name, const CScriptArray * maxima, double T)
{
    if(!(T > 1)) { ScriptSetException("The return period is more than 1 year"); return nullptr; }
    return PerCell(name,maxima,[T](const fhdist::Dist & d, int, int){ return fhdist::ReturnLevel(d,T); });
}
inline GeoMapf * ReturnPeriodMap(const std::string & name, const CScriptArray * maxima, const GeoMapf * level)
{
    std::vector<const GeoMapf *> m = fhgisapi::Maps(maxima);
    if(level == nullptr || m.empty() || level->nrRows() != m[0]->nrRows() || level->nrCols() != m[0]->nrCols()) { ScriptSetException("The level map needs the rows and columns of the maxima"); return nullptr; }
    return PerCell(name,maxima,[level](const fhdist::Dist & d, int r, int c){ float v = level->data[r][c]; return pcr::isMV(v)? fhdist::NaN : fhdist::ReturnPeriod(d,v); });
}

inline CScriptArray * StatHistogram2D(const CScriptArray * x, const CScriptArray * y, int nx, int ny)
{
    nx = std::max(1,std::min(10000,nx)); ny = std::max(1,std::min(10000,ny));
    double x0, x1, y0, y1;
    return DA(fhdist::Histogram2D(D(x),D(y),nx,ny,x0,x1,y0,y1));
}
// a map of the counts of pairs of cells: columns the values of x, rows the values of y (the coordinates of the map
// are the values, so they can be read on the map)
inline GeoMapf * Histogram2DMap(const GeoMapf * a, const GeoMapf * b, int nx, int ny)
{
    if(a == nullptr || b == nullptr || a->nrRows() != b->nrRows() || a->nrCols() != b->nrCols()) { ScriptSetException("Two maps with the same rows and columns"); return nullptr; }
    nx = std::max(2,std::min(4000,nx)); ny = std::max(2,std::min(4000,ny));
    std::vector<double> x, y;
    for(int r = 0; r < a->nrRows(); r++) for(int c = 0; c < a->nrCols(); c++)
    {
        float u = a->data[r][c], v = b->data[r][c];
        if(pcr::isMV(u) || pcr::isMV(v)) continue;
        x.push_back(u); y.push_back(v);
    }
    double x0, x1, y0, y1;
    std::vector<double> h = fhdist::Histogram2D(x,y,nx,ny,x0,x1,y0,y1);
    if(x.empty()) { ScriptSetException("No cells with values in both maps"); return nullptr; }
    GeoMapf * o = new GeoMapf(MaskedRaster<float>(ny,nx,y1,x0,(x1 - x0) / nx,-(y1 - y0) / ny),"","");
    for(int r = 0; r < ny; r++) for(int c = 0; c < nx; c++) { double v = h[(size_t)(r) * nx + c]; if(v > 0) o->data[r][c] = (float)(v); else pcr::setMV(o->data[r][c]); }
    return o;
}

// --- assimilation --------------------------------------------------------------------------------------------------------

inline bool Sizes(size_t got, size_t want, const char * what) { if(got != want) { ScriptSetException(std::string("The size of ") + what + " is " + std::to_string(got) + ", not " + std::to_string(want)); return false; } return true; }

inline CScriptArray * EnKFUpdate(const CScriptArray * ensemble, int members, const CScriptArray * predicted, const CScriptArray * obs, const CScriptArray * sd, int seed)
{
    std::vector<double> e = D(ensemble), p = D(predicted), y = D(obs), s = D(sd);
    if(members < 2 || e.size() % (size_t)(members) != 0) { ScriptSetException("The ensemble has members x states values (member by member)"); return nullptr; }
    size_t n = e.size() / (size_t)(members), m = y.size();
    if(!Sizes(p.size(),(size_t)(members) * m,"the predicted observations (members x observations)") || !Sizes(s.size(),m,"the errors of the observations")) return nullptr;
    fhassim::Mat X(n,members), HX(m,members);
    for(int j = 0; j < members; j++) { for(size_t i = 0; i < n; i++) X(i,j) = e[(size_t)(j) * n + i]; for(size_t i = 0; i < m; i++) HX(i,j) = p[(size_t)(j) * m + i]; }
    std::mt19937 rng((unsigned)(seed));
    fhassim::Mat Xa = fhassim::EnKF(X,HX,Eigen::Map<fhassim::Vec>(y.data(),m),Eigen::Map<fhassim::Vec>(s.data(),m),rng);
    std::vector<double> out((size_t)(members) * n);
    for(int j = 0; j < members; j++) for(size_t i = 0; i < n; i++) out[(size_t)(j) * n + i] = Xa(i,j);
    return DA(out);
}

// maps of members observed at points (the cells of the points), with localization over radius (0: none; units of the
// coordinates of the maps)
inline CScriptArray * EnKFUpdateMaps(const CScriptArray * members, const CScriptArray * xs, const CScriptArray * ys, const CScriptArray * obs, const CScriptArray * sd, double radius, int seed)
{
    std::vector<const GeoMapf *> m = fhgisapi::Maps(members);
    std::vector<double> x = D(xs), y = D(ys), o = D(obs), s = D(sd);
    int N = (int)(m.size());
    if(N < 2) { ScriptSetException("At least 2 members"); return nullptr; }
    for(const GeoMapf * a : m) if(a == nullptr || a->nrRows() != m[0]->nrRows() || a->nrCols() != m[0]->nrCols()) { ScriptSetException("The members need the same rows and columns"); return nullptr; }
    size_t k = o.size();
    if(!Sizes(x.size(),k,"x") || !Sizes(y.size(),k,"y") || !Sizes(s.size(),k,"the errors")) return nullptr;
    const GeoMapf * g = m[0];
    int R = g->nrRows(), C = g->nrCols();
    //the predicted observations: the cells of the points
    std::vector<int> cell(k,-1);
    fhassim::Mat HX(k,N);
    for(size_t i = 0; i < k; i++)
    {
        int c = (int)(std::floor((x[i] - g->west()) / g->cellSizeX())), r = (int)(std::floor((y[i] - g->north()) / g->cellSizeY()));
        if(r < 0 || c < 0 || r >= R || c >= C) { ScriptSetException("Observation " + std::to_string(i + 1) + " is outside the maps"); return nullptr; }
        cell[i] = r * C + c;
        for(int j = 0; j < N; j++) { float v = m[(size_t)(j)]->data[r][c]; if(pcr::isMV(v)) { ScriptSetException("Member " + std::to_string(j + 1) + " has no value at observation " + std::to_string(i + 1)); return nullptr; } HX(i,j) = v; }
    }
    fhassim::Vec hm = HX.rowwise().mean();
    fhassim::Mat HA = HX.colwise() - hm;
    fhassim::Mat Pyy = HA * HA.transpose() / (N - 1.0);
    for(size_t i = 0; i < k; i++) Pyy(i,i) += s[i] * s[i];
    fhassim::Mat Pinv = Pyy.ldlt().solve(fhassim::Mat::Identity(k,k));
    //the innovations of the members (perturbed observations)
    std::mt19937 rng((unsigned)(seed));
    std::normal_distribution<double> nd(0.0,1.0);
    fhassim::Mat D2(k,N);
    for(int j = 0; j < N; j++) for(size_t i = 0; i < k; i++) D2(i,j) = o[i] + s[i] * nd(rng) - HX(i,j);
    fhassim::Mat W = Pinv * D2;          // (k x N): per member the weights of the innovations
    std::vector<GeoMapf *> out;
    for(int j = 0; j < N; j++) out.push_back(m[(size_t)(j)]->GetCopy());
    #pragma omp parallel for schedule(monotonic:dynamic,16)
    for(int r = 0; r < R; r++)
    {
        std::vector<double> a((size_t)(N));
        for(int c = 0; c < C; c++)
        {
            bool ok = true;
            double mean = 0;
            for(int j = 0; j < N; j++) { float v = m[(size_t)(j)]->data[r][c]; if(pcr::isMV(v)) { ok = false; break; } a[(size_t)(j)] = v; mean += v; }
            if(!ok) continue;
            mean /= N;
            // the covariance of the cell with the predicted observations, localized
            Eigen::RowVectorXd pxy(k);
            double cx = g->west() + (c + 0.5) * g->cellSizeX(), cy = g->north() + (r + 0.5) * g->cellSizeY();
            for(size_t i = 0; i < k; i++)
            {
                double cv = 0;
                for(int j = 0; j < N; j++) cv += (a[(size_t)(j)] - mean) * HA(i,j);
                cv /= (N - 1.0);
                if(radius > 0) cv *= fhassim::GaspariCohn(std::hypot(cx - x[i],cy - y[i]),radius / 2.0);
                pxy(i) = cv;
            }
            Eigen::RowVectorXd inc = pxy * W;
            for(int j = 0; j < N; j++) out[(size_t)(j)]->data[r][c] = (float)(a[(size_t)(j)] + inc(j));
        }
    }
    return fhgisapi::Array(out);
}

// calls a script function with an array of numbers and returns its array (nested in the context of the script)
inline bool CallArray(asIScriptFunction * fn, const std::vector<double> & in, std::vector<double> & out, std::string & err)
{
    asIScriptContext * ctx = asGetActiveContext();
    if(ctx == nullptr) { err = "No script"; return false; }
    if(ctx->PushState() < 0) { err = "The function can not be called here"; return false; }
    CScriptArray * a = DA(in);
    bool ok = false;
    if(ctx->Prepare(fn) >= 0)
    {
        ctx->SetArgObject(0,a);
        int r = ctx->Execute();
        if(r == asEXECUTION_FINISHED)
        {
            CScriptArray * res = (CScriptArray *)(ctx->GetReturnObject());
            out = D(res);
            ok = true;
        }else if(r == asEXECUTION_EXCEPTION) err = std::string(ctx->GetExceptionString()? ctx->GetExceptionString() : "error") + " (line " + std::to_string(ctx->GetExceptionLineNumber()) + ")";
        else err = fhpar::StopRequested()? "Stopped" : "The function did not finish";
    }else err = "The function could not be prepared";
    ctx->PopState();
    a->Release();
    return ok;
}

inline CScriptArray * EsMdaFit(asIScriptFunction * fn, const CScriptArray * mean, const CScriptArray * sd, const CScriptArray * obs, const CScriptArray * osd, int members, int iterations, int seed)
{
    if(fn == nullptr) { ScriptSetException("No model function"); return nullptr; }
    std::string err, ferr;
    fhassim::Mat ens;
    auto model = [&](const std::vector<double> & p)
    {
        std::vector<double> h;
        std::string e;
        if(!CallArray(fn,p,h,e)) { if(ferr.empty()) ferr = e; if(e == "Stopped") throw std::runtime_error(e); return std::vector<double>(); }
        return h;
    };
    bool ok = false;
    try { ok = fhassim::EsMda(model,D(mean),D(sd),D(obs),D(osd),members,iterations,(unsigned)(seed),ens,err); } catch(const std::exception & e) { err = e.what(); }
    fn->Release();
    if(!ok) { ScriptSetException(err + (ferr.empty()? "" : " (" + ferr + ")")); return nullptr; }
    std::vector<double> r;
    fhassim::Vec mu = ens.rowwise().mean();
    fhassim::Vec sdv = ((ens.colwise() - mu).array().square().rowwise().sum() / (ens.cols() - 1.0)).sqrt();
    for(int i = 0; i < mu.size(); i++) r.push_back(mu(i));
    for(int i = 0; i < sdv.size(); i++) r.push_back(sdv(i));
    return DA(r);
}

inline CScriptArray * KalmanSmooth(const CScriptArray * series, double q, double r)
{
    if(!(q >= 0) || !(r > 0)) { ScriptSetException("The process variance is 0 or more, the observation variance more than 0"); return nullptr; }
    std::vector<double> xs, ps;
    fhassim::KalmanSmooth(D(series),q,r,xs,ps);
    return DA(xs);
}
inline CScriptArray * ParticleWeights(const CScriptArray * predicted, int members, const CScriptArray * obs, const CScriptArray * sd)
{
    std::vector<double> p = D(predicted), o = D(obs), s = D(sd);
    if(members < 1 || !Sizes(p.size(),(size_t)(members) * o.size(),"the predicted observations (members x observations)") || !Sizes(s.size(),o.size(),"the errors")) return nullptr;
    return DA(fhassim::ParticleWeights(p,members,o,s));
}
inline CScriptArray * ParticleResample(const CScriptArray * w, int seed) { return IA(fhassim::Resample(D(w),(unsigned)(seed))); }
inline double ParticleEffectiveSize(const CScriptArray * w) { return fhassim::EffectiveSize(D(w)); }

} // namespace fhstx

inline void FHRegisterStatsExtraScripting(asIScriptEngine * engine, const FHScriptReg & reg)
{
    using namespace fhstx;
    const char * cd = "Statistics/Distributions";
    std::string list;
    for(const std::string & a : fhdist::All()) list += (list.empty()? "" : ", ") + a;
    static std::string fitdoc = "Fits a distribution to values and returns its parameters: " + list + " (gumbel, gev, pearson3, logpearson3 and gpd with L-moments, the others by maximum likelihood). Parameters: normal mean, sd; lognormal mean, sd of ln x; exponential location, scale; gamma shape, scale; gumbel location, scale; gev location, scale, shape (xi > 0: heavy tail); pearson3 mean, sd, skew; logpearson3 the same of log10 x; weibull shape, scale; gpd location, scale, shape.";
    reg("array<double>@ DistFit(const string &in dist, const array<double> &in values)",FH_SCRIPT_PTR_FUNCTION(DistFit),cd,fitdoc.c_str());
    reg("double DistCdf(const string &in dist, const array<double> &in parameters, double x)",FH_SCRIPT_PTR_FUNCTION(DistCdf),cd,"The probability that a value is not above x.");
    reg("double DistPdf(const string &in dist, const array<double> &in parameters, double x)",FH_SCRIPT_PTR_FUNCTION(DistPdf),cd,"The probability density at x.");
    reg("double DistQuantile(const string &in dist, const array<double> &in parameters, double p)",FH_SCRIPT_PTR_FUNCTION(DistQuantile),cd,"The value that is not exceeded with probability p.");
    reg("array<double>@ DistReturnLevels(const string &in dist, const array<double> &in maxima, const array<double> &in periods)",FH_SCRIPT_PTR_FUNCTION(DistReturnLevels),cd,"The levels of return periods (years) from yearly maxima.");
    reg("array<double>@ DistReturnLevelBounds(const string &in dist, const array<double> &in maxima, const array<double> &in periods, double confidence = 0.9, int samples = 1000)",FH_SCRIPT_PTR_FUNCTION(DistReturnLevelBounds),cd,"Confidence bounds of return levels (parametric bootstrap): the lower bounds of all periods, then the upper bounds.");
    reg("double DistReturnPeriod(const string &in dist, const array<double> &in maxima, double level)",FH_SCRIPT_PTR_FUNCTION(DistReturnPeriod),cd,"The return period (years) of a level.");
    reg("string DistCompare(const array<double> &in values, const string &in dists = \"all\")",FH_SCRIPT_PTR_FUNCTION(DistCompare),cd,"The distributions (a list, or all) fitted and compared, best first (lowest AIC), as CSV: distribution, parameters, loglik, aic, ks (Kolmogorov-Smirnov D), ks_p, ad (Anderson-Darling A2), ppcc (probability plot correlation).");
    reg("string DistBest(const array<double> &in values, const string &in dists = \"all\")",FH_SCRIPT_PTR_FUNCTION(DistBest),cd,"The distribution that fits best (lowest AIC).");
    reg("Map@+ ReturnLevelMap(const string &in dist, const array<Map@> &in maxima, double period)",FH_SCRIPT_PTR_FUNCTION(ReturnLevelMap),cd,"Per cell of a series of maps of yearly maxima: the level of a return period.");
    reg("Map@+ ReturnPeriodMap(const string &in dist, const array<Map@> &in maxima, const Map &in level)",FH_SCRIPT_PTR_FUNCTION(ReturnPeriodMap),cd,"Per cell: the return period of the level of a map (for example of an event) from a series of maps of yearly maxima.");
    reg("array<double>@ StatHistogram2D(const array<double> &in x, const array<double> &in y, int nx = 20, int ny = 20)",FH_SCRIPT_PTR_FUNCTION(StatHistogram2D),"Statistics","Counts of pairs in nx x ny bins between the minima and maxima (row by row, y from high to low).");
    reg("Map@+ Histogram2DMap(const Map &in x, const Map &in y, int nx = 50, int ny = 50)",FH_SCRIPT_PTR_FUNCTION(Histogram2DMap),"Statistics","The joint histogram of two maps as a map: columns the values of x, rows the values of y (its coordinates are the values), the number of cells in every bin.");
    const char * ca = "Statistics/Assimilation";
    engine->RegisterFuncdef("array<double>@ AssimModelFunction(const array<double> &in parameters)");
    reg("array<double>@ EnKFUpdate(const array<double> &in ensemble, int members, const array<double> &in predicted, const array<double> &in observations, const array<double> &in errors, int seed = 1)",FH_SCRIPT_PTR_FUNCTION(EnKFUpdate),ca,"The ensemble Kalman filter: the states of the members (member by member) corrected with observations (with their error standard deviations), given the observations each member predicts (member by member). Returns the updated ensemble.");
    reg("array<Map@>@ EnKFUpdateMaps(const array<Map@> &in members, const array<double> &in x, const array<double> &in y, const array<double> &in observations, const array<double> &in errors, double radius = 0, int seed = 1)",FH_SCRIPT_PTR_FUNCTION(EnKFUpdateMaps),ca,"The ensemble Kalman filter for maps (soil moisture, water depth, ...) observed at points (x, y in the coordinates of the maps): the updated members. radius: the influence of an observation ends at this distance (0: everywhere).");
    reg("array<double>@ EsMdaFit(AssimModelFunction@ model, const array<double> &in prior_mean, const array<double> &in prior_sd, const array<double> &in observations, const array<double> &in errors, int members = 50, int iterations = 4, int seed = 1)",FH_SCRIPT_PTR_FUNCTION(EsMdaFit),ca,"Parameters of a model from observations (ES-MDA): the model function returns the predicted observations for parameters; it runs members x iterations times. Returns the means of the parameters, then their standard deviations.");
    reg("array<double>@ KalmanSmooth(const array<double> &in series, double process_variance, double observation_variance)",FH_SCRIPT_PTR_FUNCTION(KalmanSmooth),ca,"A series smoothed with a Kalman filter and smoother (a local level); NaN values are gaps that are filled.");
    reg("array<double>@ ParticleWeights(const array<double> &in predicted, int members, const array<double> &in observations, const array<double> &in errors)",FH_SCRIPT_PTR_FUNCTION(ParticleWeights),ca,"The weights of particles (members) from the observations they predict (member by member).");
    reg("array<int>@ ParticleResample(const array<double> &in weights, int seed = 1)",FH_SCRIPT_PTR_FUNCTION(ParticleResample),ca,"The members to keep for weights (systematic resampling, with repeats).");
    reg("double ParticleEffectiveSize(const array<double> &in weights)",FH_SCRIPT_PTR_FUNCTION(ParticleEffectiveSize),ca,"The effective number of particles of weights (resample when it is small).");
}

// (defined in fhstatsextra.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterFrequencyTool();

#endif // FHSTATSEXTRA_H
