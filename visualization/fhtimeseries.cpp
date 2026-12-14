// The functions of scripts for series (fhtimeseries.h): compiled once here.
#include <string>
#include <vector>
#include <numeric>
#include <algorithm>
#include <cmath>
#include <sstream>
#include <cassert>
#include "../external/angelscript/scriptarray.h"
#include "fhtimeseries.h"
#include "fhtables.h"
#include "fhgisanalysis.h"
#include "fhextremes.h"
#include "fhdesignstorm.h"
#include "../algorithms/timeseries/interpolate1d.h"
#include "../algorithms/timeseries/kriging.h"
#include "fhscriptcall.h"

namespace
{

using fhtable::Fail;

std::vector<double> D(const CScriptArray * a)
{
    std::vector<double> v;
    if(a == nullptr) return v;
    v.reserve(a->GetSize());
    for(asUINT i = 0; i < a->GetSize(); i++) v.push_back(*(const double *)(a->At(i)));
    return v;
}
std::vector<std::string> S(const CScriptArray * a)
{
    std::vector<std::string> v;
    if(a == nullptr) return v;
    for(asUINT i = 0; i < a->GetSize(); i++) v.push_back(*(const std::string *)(a->At(i)));
    return v;
}
std::vector<double> Times(const CScriptArray * a)
{
    std::vector<double> t;
    for(const std::string & s : S(a)) t.push_back(fhts::ParseTime(s));
    return t;
}
CScriptArray * DA(const std::vector<double> & v) { return fhtable::NumArray(v); }
CScriptArray * IA(const std::vector<int> & v)
{
    asIScriptContext * ctx = asGetActiveContext();
    if(ctx == nullptr) return nullptr;
    CScriptArray * a = CScriptArray::Create(ctx->GetEngine()->GetTypeInfoByDecl("array<int>"),(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(int *)(a->At((asUINT)(i))) = v[i];
    return a;
}
bool Same(size_t a, size_t b, const char * what)
{
    if(a == b) return true;
    Fail(std::string("The arrays of ") + what + " differ in length (" + std::to_string(a) + " and " + std::to_string(b) + ")");
    return false;
}
double Opt(const std::map<std::string,std::string> & o, const char * k, double def)
{
    auto it = o.find(k);
    if(it == o.end()) return def;
    double v = fhtable::Num(it->second);
    return std::isnan(v)? def : v;
}
std::string OptS(const std::map<std::string,std::string> & o, const char * k, const std::string & def)
{
    auto it = o.find(k);
    return it == o.end()? def : it->second;
}
FHTable * NewTable(const std::vector<std::string> & cols) { FHTable * t = new FHTable(); t->cols = cols; return t; }
void AddRow(FHTable * t, const std::vector<double> & v)
{
    std::vector<std::string> r;
    for(double x : v) r.push_back(fhtable::Text(x));
    t->rows.push_back(r);
}

// ---------------------------------------------------------------------------------------------------------------
// arrays

CScriptArray * ArgSort(const CScriptArray * a, bool asc)
{
    std::vector<double> v = D(a);
    std::vector<int> idx(v.size());
    std::iota(idx.begin(),idx.end(),0);
    // NaN last in both orders
    std::stable_sort(idx.begin(),idx.end(),[&](int i, int j)
    {
        double x = v[(size_t)i], y = v[(size_t)j];
        if(std::isnan(x)) return false;
        if(std::isnan(y)) return true;
        return asc? x < y : x > y;
    });
    return IA(idx);
}
CScriptArray * ArgSortText(const CScriptArray * a, bool asc)
{
    std::vector<std::string> v = S(a);
    std::vector<int> idx(v.size());
    std::iota(idx.begin(),idx.end(),0);
    std::stable_sort(idx.begin(),idx.end(),[&](int i, int j) { return asc? v[(size_t)i] < v[(size_t)j] : v[(size_t)i] > v[(size_t)j]; });
    return IA(idx);
}
CScriptArray * Ranks(const CScriptArray * a)
{
    std::vector<double> v = D(a), r(v.size(),NAN);
    std::vector<size_t> idx;
    for(size_t i = 0; i < v.size(); i++) if(std::isfinite(v[i])) idx.push_back(i);
    std::sort(idx.begin(),idx.end(),[&](size_t i, size_t j) { return v[i] < v[j]; });
    for(size_t k = 0; k < idx.size();)
    {
        size_t j = k;
        while(j < idx.size() && v[idx[j]] == v[idx[k]]) j++;
        for(size_t q = k; q < j; q++) r[idx[q]] = 0.5 * (double)(k + j - 1) + 1.0;
        k = j;
    }
    return DA(r);
}
CScriptArray * SortedUnique(const CScriptArray * a)
{
    std::vector<double> v;
    for(double x : D(a)) if(!std::isnan(x)) v.push_back(x);
    std::sort(v.begin(),v.end());
    v.erase(std::unique(v.begin(),v.end()),v.end());
    return DA(v);
}
CScriptArray * Reorder(const CScriptArray * a, const CScriptArray * order)
{
    std::vector<double> v = D(a), o;
    for(asUINT i = 0; i < order->GetSize(); i++)
    {
        int k = *(const int *)(order->At(i));
        if(k < 0 || (size_t)(k) >= v.size()) { Fail("Index " + std::to_string(k) + " is not in the array"); return nullptr; }
        o.push_back(v[(size_t)k]);
    }
    return DA(o);
}

// ---------------------------------------------------------------------------------------------------------------
// tables

// sorts rows by several columns (names or numbers from 0), each ascending or not; numbers as numbers, NaN last
FHTable * SortRows(const FHTable * t, const std::vector<int> & cols, const std::vector<bool> & asc)
{
    FHTable * o = new FHTable(*t);
    std::vector<bool> num;
    for(int c : cols) num.push_back(fhtable::Numeric(*t,c));
    // the numbers once, not in every comparison
    std::vector<std::vector<double>> key(cols.size());
    for(size_t k = 0; k < cols.size(); k++) if(num[k]) for(const auto & r : t->rows) key[k].push_back(fhtable::Num(r[(size_t)(cols[k])]));
    std::vector<size_t> idx(t->rows.size());
    std::iota(idx.begin(),idx.end(),0);
    std::stable_sort(idx.begin(),idx.end(),[&](size_t i, size_t j)
    {
        for(size_t k = 0; k < cols.size(); k++)
        {
            bool up = k < asc.size()? asc[k] : true;
            if(num[k])
            {
                double x = key[k][i], y = key[k][j];
                if(std::isnan(x) && std::isnan(y)) continue;
                if(std::isnan(x)) return false;
                if(std::isnan(y)) return true;
                if(x != y) return up? x < y : x > y;
            }else
            {
                const std::string & x = t->rows[i][(size_t)(cols[k])], & y = t->rows[j][(size_t)(cols[k])];
                if(x != y) return up? x < y : x > y;
            }
        }
        return false;
    });
    for(size_t i = 0; i < idx.size(); i++) o->rows[i] = t->rows[idx[i]];
    return o;
}
FHTable * SortByNames(const CScriptArray * names, const CScriptArray * ascending, const FHTable * t)
{
    std::vector<int> cols;
    for(const std::string & n : S(names)) { int c = t->NeedCol(n); if(c < 0) return nullptr; cols.push_back(c); }
    std::vector<bool> asc;
    if(ascending) for(asUINT i = 0; i < ascending->GetSize(); i++) asc.push_back(*(const bool *)(ascending->At(i)));
    return SortRows(t,cols,asc);
}
FHTable * SortByIndex(int column, bool asc, const FHTable * t)
{
    if(column < 0 || column >= (int)(t->cols.size())) { Fail("Column " + std::to_string(column) + " is not in the table"); return nullptr; }
    return SortRows(t,{column},{asc});
}
FHTable * SortByIndexes(const CScriptArray * columns, const CScriptArray * ascending, const FHTable * t)
{
    std::vector<int> cols;
    for(asUINT i = 0; i < columns->GetSize(); i++)
    {
        int c = *(const int *)(columns->At(i));
        if(c < 0 || c >= (int)(t->cols.size())) { Fail("Column " + std::to_string(c) + " is not in the table"); return nullptr; }
        cols.push_back(c);
    }
    std::vector<bool> asc;
    if(ascending) for(asUINT i = 0; i < ascending->GetSize(); i++) asc.push_back(*(const bool *)(ascending->At(i)));
    return SortRows(t,cols,asc);
}
// sorts the columns by the values of a row (-1: by the names of the columns)
FHTable * SortColumns(int row, bool asc, const FHTable * t)
{
    if(row < -1 || row >= (int)(t->rows.size())) { Fail("Row " + std::to_string(row) + " is not in the table"); return nullptr; }
    size_t nc = t->cols.size();
    std::vector<size_t> idx(nc);
    std::iota(idx.begin(),idx.end(),0);
    auto text = [&](size_t c) -> const std::string & { return row < 0? t->cols[c] : t->rows[(size_t)(row)][c]; };
    std::stable_sort(idx.begin(),idx.end(),[&](size_t i, size_t j)
    {
        double x = fhtable::Num(text(i)), y = fhtable::Num(text(j));
        if(!std::isnan(x) && !std::isnan(y)) return asc? x < y : x > y;
        if(std::isnan(x) != std::isnan(y)) return std::isnan(y);
        return asc? text(i) < text(j) : text(i) > text(j);
    });
    FHTable * o = new FHTable();
    for(size_t c : idx) o->cols.push_back(t->cols[c]);
    for(const auto & r : t->rows) { std::vector<std::string> x; for(size_t c : idx) x.push_back(r[c]); o->rows.push_back(x); }
    return o;
}
// the rows become columns: the first column holds the names of the columns
FHTable * Transpose(const FHTable * t)
{
    FHTable * o = new FHTable();
    o->cols.push_back("column");
    for(size_t r = 0; r < t->rows.size(); r++) o->cols.push_back(std::to_string(r));
    for(size_t c = 0; c < t->cols.size(); c++)
    {
        std::vector<std::string> x = {t->cols[c]};
        for(const auto & r : t->rows) x.push_back(r[c]);
        o->rows.push_back(x);
    }
    return o;
}
CScriptArray * RowNumbers(int row, const FHTable * t)
{
    if(row < 0 || row >= (int)(t->rows.size())) { Fail("Row " + std::to_string(row) + " is not in the table"); return nullptr; }
    std::vector<double> v;
    for(const std::string & s : t->rows[(size_t)(row)]) v.push_back(fhtable::Num(s));
    return DA(v);
}
bool XYOf(const FHTable * t, const std::string & xc, const std::string & yc, std::vector<double> & x, std::vector<double> & y, bool * is_dates = nullptr)
{
    int a = t->NeedCol(xc), b = t->NeedCol(yc);
    if(a < 0 || b < 0) return false;
    bool dates = false;
    for(const auto & r : t->rows)
    {
        bool d = false;
        double v = fhts::ParseTime(r[(size_t)(a)],&d);
        dates = dates || d;
        x.push_back(v);
        y.push_back(fhtable::Num(r[(size_t)(b)]));
    }
    if(is_dates) *is_dates = dates;
    return true;
}
CScriptArray * TableInterpolate(const std::string & xc, const std::string & yc, const CScriptArray * xi, const std::string & method, const FHTable * t)
{
    std::vector<double> x, y;
    if(!XYOf(t,xc,yc,x,y)) return nullptr;
    return DA(fhts::Interpolate1D(x,y,D(xi),fhtable::Lower(method)));
}
double TableInterpolate1(const std::string & xc, const std::string & yc, double xi, const std::string & method, const FHTable * t)
{
    std::vector<double> x, y;
    if(!XYOf(t,xc,yc,x,y)) return NAN;
    return fhts::Interpolate1D(x,y,{xi},fhtable::Lower(method))[0];
}
CScriptArray * TableInterpolateTimes(const std::string & xc, const std::string & yc, const CScriptArray * times, const std::string & method, const FHTable * t)
{
    std::vector<double> x, y, xi;
    if(!XYOf(t,xc,yc,x,y)) return nullptr;
    for(const std::string & s : S(times)) xi.push_back(fhts::ParseTime(s));
    return DA(fhts::Interpolate1D(x,y,xi,fhtable::Lower(method)));
}

// the correlation of every two numeric columns: pearson, spearman or kendall
double Kendall(const std::vector<double> & x, const std::vector<double> & y)
{
    double c = 0, d = 0, tx = 0, ty = 0;
    size_t n = x.size();
    for(size_t i = 0; i < n; i++) for(size_t j = i + 1; j < n; j++)
    {
        double a = x[i] - x[j], b = y[i] - y[j];
        if(a == 0 && b == 0) continue;
        if(a == 0) { tx++; continue; }
        if(b == 0) { ty++; continue; }
        if(a * b > 0) c++; else d++;
    }
    double den = std::sqrt((c + d + tx) * (c + d + ty));
    return den > 0? (c - d) / den : NAN;
}
std::vector<double> RankOf(const std::vector<double> & v)
{
    std::vector<size_t> idx(v.size());
    std::iota(idx.begin(),idx.end(),0);
    std::sort(idx.begin(),idx.end(),[&](size_t i, size_t j) { return v[i] < v[j]; });
    std::vector<double> r(v.size());
    for(size_t k = 0; k < idx.size();) { size_t j = k; while(j < idx.size() && v[idx[j]] == v[idx[k]]) j++; for(size_t q = k; q < j; q++) r[idx[q]] = 0.5 * (double)(k + j - 1); k = j; }
    return r;
}
double Correlate(const std::vector<double> & x0, const std::vector<double> & y0, const std::string & method)
{
    std::vector<double> x, y;
    for(size_t i = 0; i < x0.size() && i < y0.size(); i++) if(std::isfinite(x0[i]) && std::isfinite(y0[i])) { x.push_back(x0[i]); y.push_back(y0[i]); }
    if(x.size() < 3) return NAN;
    if(method == "spearman") return fhts::Pearson(RankOf(x),RankOf(y));
    if(method == "kendall")
    {
        if(x.size() > 4000) { x.resize(4000); y.resize(4000); }
        return Kendall(x,y);
    }
    return fhts::Pearson(x,y);
}
FHTable * CorrelationMatrix(const std::string & method, const FHTable * t)
{
    std::vector<int> num;
    for(int c = 0; c < (int)(t->cols.size()); c++) if(fhtable::Numeric(*t,c)) num.push_back(c);
    std::vector<std::vector<double>> v(num.size());
    for(size_t k = 0; k < num.size(); k++) for(const auto & r : t->rows) v[k].push_back(fhtable::Num(r[(size_t)(num[k])]));
    FHTable * o = new FHTable();
    o->cols.push_back("column");
    for(int c : num) o->cols.push_back(t->cols[(size_t)c]);
    std::string m = fhtable::Lower(method);
    for(size_t a = 0; a < num.size(); a++)
    {
        std::vector<std::string> row = {t->cols[(size_t)(num[a])]};
        for(size_t b = 0; b < num.size(); b++) row.push_back(fhtable::Text(a == b? 1.0 : Correlate(v[a],v[b],m)));
        o->rows.push_back(row);
    }
    return o;
}

// ---------------------------------------------------------------------------------------------------------------
// values between points

CScriptArray * Interp1(const CScriptArray * x, const CScriptArray * y, const CScriptArray * xi, const std::string & method, bool extrapolate)
{
    if(!Same(x->GetSize(),y->GetSize(),"x and y")) return nullptr;
    std::string m = fhtable::Lower(method);
    if(std::find(fhts::Methods1D().begin(),fhts::Methods1D().end(),m) == fhts::Methods1D().end()) { Fail("No method " + method + " (linear, nearest, step, cubic, akima, pchip, kriging)"); return nullptr; }
    return DA(fhts::Interpolate1D(D(x),D(y),D(xi),m,extrapolate));
}
double Interp1One(const CScriptArray * x, const CScriptArray * y, double xi, const std::string & method, bool extrapolate)
{
    if(!Same(x->GetSize(),y->GetSize(),"x and y")) return NAN;
    return fhts::Interpolate1D(D(x),D(y),{xi},fhtable::Lower(method),extrapolate)[0];
}
double MapBicubic(const GeoMapf * m, double x, double y)
{
    if(m == nullptr) return NAN;
    double c = (x - m->west()) / m->cellSizeX() - 0.5, r = (y - m->north()) / m->cellSizeY() - 0.5;
    if(r < -0.5 || c < -0.5 || r > m->nrRows() - 0.5 || c > m->nrCols() - 0.5) return NAN;
    return fhts::Bicubic([&](int rr, int cc) { float v = m->data[rr][cc]; return pcr::isMV(v)? (double)(NAN) : (double)(v); },m->nrRows(),m->nrCols(),r,c);
}
fhts::Points PointsOf(const CScriptArray * x, const CScriptArray * y, const CScriptArray * v)
{
    fhts::Points p;
    p.x = D(x); p.y = D(y); p.v = D(v);
    return fhts::CleanPoints(p);
}
fhts::Variogram VariogramOf(const fhts::Points & p, const std::string & model)
{
    double m = 0, s = 0;
    for(double a : p.v) m += a;
    m /= std::max<size_t>(1,p.v.size());
    for(double a : p.v) s += (a - m) * (a - m);
    return fhts::FitVariogram(fhts::Experimental(p),fhtable::Lower(model),s / std::max<size_t>(1,p.v.size() - 1));
}
std::string VariogramText(const fhts::Variogram & vg)
{
    std::ostringstream o;
    o << "model=" << vg.model << "; nugget=" << vg.nugget << "; sill=" << vg.sill << "; range=" << vg.range;
    return o.str();
}
std::string VariogramFitS(const CScriptArray * x, const CScriptArray * y, const CScriptArray * v, const std::string & model)
{
    if(!Same(x->GetSize(),y->GetSize(),"x and y") || !Same(x->GetSize(),v->GetSize(),"x and the values")) return "";
    fhts::Points p = PointsOf(x,y,v);
    if(p.v.size() < 3) { Fail("At least 3 points"); return ""; }
    return VariogramText(VariogramOf(p,model));
}
FHTable * KrigingS(const CScriptArray * x, const CScriptArray * y, const CScriptArray * v, const CScriptArray * xi, const CScriptArray * yi, const std::string & model, int neighbours)
{
    if(!Same(x->GetSize(),y->GetSize(),"x and y") || !Same(x->GetSize(),v->GetSize(),"x and the values") || !Same(xi->GetSize(),yi->GetSize(),"xi and yi")) return nullptr;
    fhts::Points p = PointsOf(x,y,v);
    if(p.v.size() < 3) { Fail("At least 3 points"); return nullptr; }
    fhts::Variogram vg = VariogramOf(p,model);
    std::vector<double> X = D(xi), Y = D(yi), e, var;
    fhts::KrigeMany(p,vg,X,Y,(size_t)(std::max(2,neighbours)),e,var);
    FHTable * t = NewTable({"x","y","estimate","variance","sd"});
    for(size_t i = 0; i < X.size(); i++) AddRow(t,{X[i],Y[i],e[i],var[i],std::sqrt(var[i])});
    return t;
}
FHTable * Kriging1DS(const CScriptArray * x, const CScriptArray * v, const CScriptArray * xi, const std::string & model)
{
    if(!Same(x->GetSize(),v->GetSize(),"x and the values")) return nullptr;
    std::vector<double> X = D(xi), var;
    std::vector<double> e = fhts::Krige1D(D(x),D(v),X,&var,fhtable::Lower(model));
    FHTable * t = NewTable({"x","estimate","variance","sd"});
    for(size_t i = 0; i < X.size(); i++) AddRow(t,{X[i],e[i],var[i],std::sqrt(var[i])});
    return t;
}
// the centres of the cells of a map
void Centres(const GeoMapf * g, std::vector<double> & x, std::vector<double> & y)
{
    for(int r = 0; r < g->nrRows(); r++) for(int c = 0; c < g->nrCols(); c++) { fhgis::XY q = fhgis::CenterOf(g,r,c); x.push_back(q.first); y.push_back(q.second); }
}
CScriptArray * MapsOf(const GeoMapf * like, const std::vector<double> & e, const std::vector<double> & var)
{
    GeoMapf * a = fhgis::NewMV(like), * b = fhgis::NewMV(like);
    size_t k = 0;
    for(int r = 0; r < like->nrRows(); r++) for(int c = 0; c < like->nrCols(); c++, k++)
    {
        if(std::isfinite(e[k])) a->data[r][c] = (float)(e[k]);
        if(std::isfinite(var[k])) b->data[r][c] = (float)(std::sqrt(var[k]));
    }
    CScriptArray * o = fhgisapi::Array({a,b});
    a->decRef(); b->decRef();
    return o;
}
CScriptArray * KrigingMapsS(const CScriptArray * x, const CScriptArray * y, const CScriptArray * v, const GeoMapf * grid, const std::string & model, int neighbours)
{
    if(grid == nullptr || !Same(x->GetSize(),y->GetSize(),"x and y") || !Same(x->GetSize(),v->GetSize(),"x and the values")) return nullptr;
    fhts::Points p = PointsOf(x,y,v);
    if(p.v.size() < 3) { Fail("At least 3 points"); return nullptr; }
    std::vector<double> X, Y, e, var;
    Centres(grid,X,Y);
    fhts::KrigeMany(p,VariogramOf(p,model),X,Y,(size_t)(std::max(2,neighbours)),e,var);
    return MapsOf(grid,e,var);
}
CScriptArray * CoKrigingMapsS(const CScriptArray * x, const CScriptArray * y, const CScriptArray * v, const GeoMapf * sec, const std::string & model, int neighbours)
{
    if(sec == nullptr || !Same(x->GetSize(),y->GetSize(),"x and y") || !Same(x->GetSize(),v->GetSize(),"x and the values")) return nullptr;
    fhts::Points p = PointsOf(x,y,v);
    std::vector<double> s;
    for(size_t i = 0; i < p.v.size(); i++) s.push_back(MapBicubic(sec,p.x[i],p.y[i]));
    if(p.v.size() < 3) { Fail("At least 3 points"); return nullptr; }
    fhts::CoKrigingModel cm = fhts::FitCoKriging(p,s,fhtable::Lower(model));
    std::vector<double> X, Y, S0, e, var;
    Centres(sec,X,Y);
    for(int r = 0; r < sec->nrRows(); r++) for(int c = 0; c < sec->nrCols(); c++) { float a = sec->data[r][c]; S0.push_back(pcr::isMV(a)? (double)(NAN) : (double)(a)); }
    fhts::CoKrigeMany(p,cm,X,Y,S0,(size_t)(std::max(2,neighbours)),e,var);
    return MapsOf(sec,e,var);
}

// ---------------------------------------------------------------------------------------------------------------
// time series

double TimeSeconds(const std::string & t) { return fhts::ParseTime(t); }
std::string TimeText(double s, bool with_time) { return std::isfinite(s)? fhts::FormatTime(s,with_time) : std::string(); }
CScriptArray * TimesSeconds(const CScriptArray * t) { return DA(Times(t)); }

fhts::QualityOptions QualityOf(const std::string & options)
{
    auto o = fhtable::Opts(options);
    fhts::QualityOptions q;
    q.min = Opt(o,"min",-INFINITY);
    q.max = Opt(o,"max",INFINITY);
    q.window = (int)(Opt(o,"window",7));
    q.spike = Opt(o,"spike",5.0);
    q.max_step = Opt(o,"step",0.0);
    q.flat = (int)(Opt(o,"flat",0));
    q.flat_tolerance = Opt(o,"flat_tolerance",0.0);
    q.flat_zero = OptS(o,"flat_zero","false") == "true";
    if(o.count("codes"))
    {
        q.codes.clear();
        std::stringstream ss(o["codes"]);
        std::string p;
        while(std::getline(ss,p,',')) { double v = fhtable::Num(p); if(!std::isnan(v)) q.codes.push_back(v); }
    }
    return q;
}
CScriptArray * QualityFlagsS(const CScriptArray * v, const std::string & options) { return IA(fhts::QualityFlags(D(v),QualityOf(options))); }
CScriptArray * CleanS(const CScriptArray * v, const std::string & options, const std::string & replace)
{
    std::vector<double> x = D(v);
    std::vector<int> f = fhts::QualityFlags(x,QualityOf(options));
    std::string r = fhtable::Lower(fhtable::Trim(replace));
    if(r == "interpolate") return DA(fhts::CleanSeries(x,f,NAN,true));
    double rv = r == "nan" || r.empty()? NAN : fhtable::Num(r);
    if(std::isnan(rv) && r != "nan" && !r.empty()) { Fail("replace: nan, interpolate or a number, not " + replace); return nullptr; }
    return DA(fhts::CleanSeries(x,f,rv,false));
}
CScriptArray * CrossCorrS(const CScriptArray * x, const CScriptArray * y, int lag) { return DA(fhts::CrossCorrelation(D(x),D(y),std::max(0,lag))); }
CScriptArray * AutoCorrS(const CScriptArray * x, int lag) { return DA(fhts::AutoCorrelation(D(x),std::max(0,lag))); }
int PeriodS(const CScriptArray * x, int lag) { return fhts::DetectPeriod(fhts::FillGaps(D(x)),lag); }
FHTable * ForecastS(const CScriptArray * v, int horizon, const std::string & options)
{
    auto o = fhtable::Opts(options);
    fhts::Forecast f = fhts::ForecastSeries(D(v),horizon,(int)(Opt(o,"period",-1)),fhtable::Lower(OptS(o,"method","ensemble")),Opt(o,"confidence",0.9),
                                            (int)(Opt(o,"paths",500)),(unsigned)(Opt(o,"seed",1)),Opt(o,"min",-INFINITY));
    if(f.mean.empty()) { Fail(f.info); return nullptr; }
    FHTable * t = NewTable({"step","mean","median","lower","upper"});
    for(size_t i = 0; i < f.mean.size(); i++) AddRow(t,{(double)(i + 1),f.mean[i],f.median[i],f.lower[i],f.upper[i]});
    return t;
}
CScriptArray * SyntheticS(const CScriptArray * v, int length, int period, int seed)
{
    if(length < 1) { Fail("The length is at least 1"); return nullptr; }
    std::vector<double> s = fhts::SyntheticSeries(D(v),(size_t)(length),period,(unsigned)(seed));
    if(s.empty()) { Fail("At least 8 values"); return nullptr; }
    return DA(s);
}
FHTable * RainGeneratorS(const FHTable * st, const std::string & start, const std::string & end, const std::string & options)
{
    auto o = fhtable::Opts(options);
    std::vector<double> t, v;
    bool dates = false;
    if(!XYOf(st,OptS(o,"time",st->cols.empty()? "time" : st->cols[0]),OptS(o,"value",st->cols.size() > 1? st->cols[1] : "value"),t,v,&dates)) return nullptr;
    fhts::RainModel md = fhts::FitRain(t,v,Opt(o,"wet",0.1),dates,(int)(Opt(o,"period",0)));
    bool sd = false, ed = false;
    double t0 = fhts::ParseTime(start,&sd), t1 = fhts::ParseTime(end,&ed);
    if(!std::isfinite(t0) || !std::isfinite(t1) || t1 <= t0) { Fail("start and end: dates (2030-01-01) with end after start"); return nullptr; }
    int split = std::max(1,(int)(Opt(o,"split",1))), join = std::max(1,(int)(Opt(o,"join",1)));
    size_t steps = (size_t)(std::ceil((t1 - t0) / md.step));
    std::vector<double> r = fhts::GenerateRain(md,t0,steps,(unsigned)(Opt(o,"seed",1)),split,Opt(o,"alpha",0.5),join);
    double dt = md.step / split * join;
    FHTable * out = NewTable({"time","rain"});
    for(size_t i = 0; i < r.size(); i++)
    {
        double ti = t0 + (double)(i) * dt;
        out->rows.push_back({dates? fhts::FormatTime(ti,std::fmod(dt,86400.0) != 0.0) : fhtable::Text(ti),fhtable::Text(r[i])});
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// extremes

CScriptArray * LMomentsS(const CScriptArray * v)
{
    double l1, l2, t3, t4;
    std::vector<double> x;
    for(double a : D(v)) if(std::isfinite(a)) x.push_back(a);
    if(!fhdist::LMoments(x,l1,l2,t3,t4)) { Fail("At least 4 values"); return nullptr; }
    return DA({l1,l2,t3,t4});
}
FHTable * AnnualMaximaS(const CScriptArray * times, const CScriptArray * v)
{
    if(!Same(times->GetSize(),v->GetSize(),"times and values")) return nullptr;
    std::vector<double> ys, mx;
    fhts::AnnualMaxima(Times(times),D(v),ys,mx);
    FHTable * t = NewTable({"year","maximum"});
    for(size_t i = 0; i < ys.size(); i++) AddRow(t,{ys[i],mx[i]});
    return t;
}
CScriptArray * PeaksS(const CScriptArray * v, double threshold, int separation) { return DA(fhext::Peaks(D(v),threshold,separation)); }
CScriptArray * POTS(const CScriptArray * v, double years, double threshold, const CScriptArray * T, int separation)
{
    std::string err;
    std::vector<double> l = fhext::POTLevels(D(v),years,threshold,separation,D(T),err);
    if(l.empty()) { Fail(err); return nullptr; }
    return DA(l);
}
CScriptArray * MEVS(const CScriptArray * times, const CScriptArray * v, const CScriptArray * T, double threshold, int separation)
{
    if(!Same(times->GetSize(),v->GetSize(),"times and values")) return nullptr;
    std::string err;
    std::vector<double> l = fhext::MEVLevels(Times(times),D(v),threshold,separation,D(T),err);
    if(l.empty()) { Fail(err); return nullptr; }
    return DA(l);
}
CScriptArray * ParamMapsS(const std::string & name, const CScriptArray * maxima)
{
    std::vector<const GeoMapf *> m = fhgisapi::Maps(maxima);
    if(m.size() < 3) { Fail("At least 3 maps of maxima"); return nullptr; }
    for(const GeoMapf * x : m) if(x == nullptr || x->nrRows() != m[0]->nrRows() || x->nrCols() != m[0]->nrCols()) { Fail("The maps need the same rows and columns"); return nullptr; }
    std::string nm = fhtable::Lower(name);
    if(fhdist::Names(nm).empty()) { Fail("No distribution " + name); return nullptr; }
    int np = fhdist::NParams(nm), R = m[0]->nrRows(), C = m[0]->nrCols();
    std::vector<GeoMapf *> out;
    for(int k = 0; k < np; k++) out.push_back(fhgis::NewMV(m[0]));
    #pragma omp parallel for schedule(monotonic:dynamic,8)
    for(int r = 0; r < R; r++)
    {
        std::vector<double> v;
        for(int c = 0; c < C; c++)
        {
            v.clear();
            for(const GeoMapf * x : m) { float a = x->data[r][c]; if(!pcr::isMV(a) && std::isfinite(a)) v.push_back(a); }
            if(v.size() < 3) continue;
            std::string err;
            fhdist::Dist d = fhdist::Fit(nm,v,err);
            if(!d.ok) continue;
            for(int k = 0; k < np && k < (int)(d.p.size()); k++) out[(size_t)k]->data[r][c] = (float)(d.p[(size_t)k]);
        }
    }
    CScriptArray * a = fhgisapi::Array(out);
    for(GeoMapf * x : out) x->decRef();
    return a;
}

// ---------------------------------------------------------------------------------------------------------------
// rain and discharge

FHTable * IDFS(const CScriptArray * times, const CScriptArray * v, const CScriptArray * durations, const CScriptArray * T, const std::string & dist)
{
    if(!Same(times->GetSize(),v->GetSize(),"times and values")) return nullptr;
    std::string err;
    std::vector<double> Tv = D(T);
    fhext::IDF r = fhext::IDFOf(Times(times),D(v),D(durations),Tv,fhtable::Lower(dist),err);
    if(r.durations.empty()) { Fail(err); return nullptr; }
    std::vector<std::string> cols = {"duration_h"};
    for(double t : Tv) cols.push_back("T" + fhtable::Text(t));
    FHTable * o = NewTable(cols);
    for(size_t i = 0; i < r.durations.size(); i++) { std::vector<double> row = {r.durations[i]}; row.insert(row.end(),r.intensity[i].begin(),r.intensity[i].end()); AddRow(o,row); }
    return o;
}
CScriptArray * ShermanFitS(const CScriptArray * durations, const CScriptArray * intensities)
{
    if(!Same(durations->GetSize(),intensities->GetSize(),"durations and intensities")) return nullptr;
    FHSherman s = FHFitSherman(D(durations),D(intensities));
    return DA({s.a,s.b,s.n,s.r2});
}
FHTable * ChicagoS(double a, double b, double n, double hours, double step_min, double peak)
{
    FHSherman s;
    s.a = a; s.b = b; s.n = n;
    if(!(hours > 0) || !(step_min > 0) || !(peak > 0 && peak < 1)) { Fail("hours > 0, step > 0 and the peak between 0 and 1"); return nullptr; }
    FHDesignStorm d = FHChicagoStorm(s,hours,step_min,peak);
    FHTable * t = NewTable({"minutes","intensity","depth","cumulative"});
    for(const FHHyetoStep & h : d.steps) AddRow(t,{h.t_min,h.intensity,h.depth,h.cum});
    return t;
}
CScriptArray * RunoffCNS(const CScriptArray * rain, double cn, double ia) { return DA(fhts::RunoffCN(D(rain),cn,ia)); }
CScriptArray * UnitHydrographS(const std::string & method, double area, double step_h, double tc_h, double k_h, double n)
{
    std::string m = fhtable::Lower(method);
    if(m != "scs" && m != "triangular" && m != "nash" && m != "reservoir") { Fail("No unit hydrograph " + method + " (scs, triangular, nash, reservoir)"); return nullptr; }
    if(!(area > 0) || !(step_h > 0)) { Fail("The area and the step are above 0"); return nullptr; }
    return DA(fhts::UnitHydrograph(m,area,step_h,tc_h,k_h,n));
}
CScriptArray * HydrographS(const CScriptArray * rain, double area, double step_h, const std::string & options)
{
    auto o = fhtable::Opts(options);
    std::vector<double> r = D(rain), e;
    double cn = Opt(o,"cn",0.0);
    if(cn > 0) e = fhts::RunoffCN(r,cn,Opt(o,"ia",0.2));
    else e = fhts::RunoffLoss(r,step_h,Opt(o,"loss",0.0),Opt(o,"coefficient",1.0));
    double tc = Opt(o,"tc",0.0);
    if(!(tc > 0) && o.count("length")) tc = fhts::KirpichTc(Opt(o,"length",1000.0),Opt(o,"slope",0.01));
    if(!(tc > 0)) tc = 1.0;
    std::string m = fhtable::Lower(OptS(o,"method","scs"));
    std::vector<double> uh = fhts::UnitHydrograph(m,area,step_h,tc,Opt(o,"k",tc * 0.6),Opt(o,"n",3.0));
    return DA(fhts::Convolve(e,uh,Opt(o,"base",0.0)));
}

}

void FHRegisterTimeSeriesScripting(asIScriptEngine * engine, const FHScriptReg & reg)
{
    auto m = [&](const char * decl, const asSFuncPtr & f)
    {
        int q = engine->RegisterObjectMethod("Table",decl,f,FH_SCRIPT_CONV_OBJLAST);
        assert(q >= 0);
        (void)(q);
    };
    m("Table@ SortBy(const array<string> &in columns, const array<bool> &in ascending) const",FH_SCRIPT_PTR_OBJLAST(SortByNames));
    m("Table@ SortBy(int column, bool ascending = true) const",FH_SCRIPT_PTR_OBJLAST(SortByIndex));
    m("Table@ SortBy(const array<int> &in columns, const array<bool> &in ascending) const",FH_SCRIPT_PTR_OBJLAST(SortByIndexes));
    m("Table@ SortColumns(int row = -1, bool ascending = true) const",FH_SCRIPT_PTR_OBJLAST(SortColumns));
    m("Table@ Transpose() const",FH_SCRIPT_PTR_OBJLAST(Transpose));
    m("array<double>@ RowNumbers(int row) const",FH_SCRIPT_PTR_OBJLAST(RowNumbers));
    m("array<double>@ Interpolate(const string &in x, const string &in y, const array<double> &in at, const string &in method = \"linear\") const",FH_SCRIPT_PTR_OBJLAST(TableInterpolate));
    m("double Interpolate(const string &in x, const string &in y, double at, const string &in method = \"linear\") const",FH_SCRIPT_PTR_OBJLAST(TableInterpolate1));
    m("array<double>@ InterpolateTimes(const string &in time, const string &in y, const array<string> &in at, const string &in method = \"linear\") const",FH_SCRIPT_PTR_OBJLAST(TableInterpolateTimes));
    m("Table@ CorrelationMatrix(const string &in method = \"pearson\") const",FH_SCRIPT_PTR_OBJLAST(CorrelationMatrix));

    const char * ca = "Statistics/Arrays", * ci = "Statistics/Interpolation", * ct = "Statistics/Time series", * ce = "Statistics/Extremes", * ch = "Hydrology/Rainfall";
    reg("array<int>@ ArgSort(const array<double> &in values, bool ascending = true)",FH_SCRIPT_PTR_FUNCTION(ArgSort),ca,"The order that sorts the values (the positions, from 0; NaN last); Reorder(other, order) puts other arrays in the same order. a.sortAsc() and a.sortDesc() sort an array itself.");
    reg("array<int>@ ArgSort(const array<string> &in values, bool ascending = true)",FH_SCRIPT_PTR_FUNCTION(ArgSortText),ca,"The order that sorts texts (the positions, from 0).");
    reg("array<double>@ Ranks(const array<double> &in values)",FH_SCRIPT_PTR_FUNCTION(Ranks),ca,"The ranks of the values (1 for the smallest, ties get their average rank, NaN stays NaN).");
    reg("array<double>@ SortedUnique(const array<double> &in values)",FH_SCRIPT_PTR_FUNCTION(SortedUnique),ca,"The different values, sorted (without NaN).");
    reg("array<double>@ Reorder(const array<double> &in values, const array<int> &in order)",FH_SCRIPT_PTR_FUNCTION(Reorder),ca,"The values in the order of positions (as from ArgSort).");
    reg("array<double>@ Interpolate1D(const array<double> &in x, const array<double> &in y, const array<double> &in at, const string &in method = \"linear\", bool extrapolate = false)",FH_SCRIPT_PTR_FUNCTION(Interp1),ci,"Values between points (x, y): linear, nearest, step (the value before), cubic (natural spline through all points), akima (a local spline, no overshoot near outliers), pchip (monotone: no overshoot at all) or kriging (with a fitted variogram). Outside the points the end values, or (extrapolate) the end pieces continued.");
    reg("double Interpolate1D(const array<double> &in x, const array<double> &in y, double at, const string &in method = \"linear\", bool extrapolate = false)",FH_SCRIPT_PTR_FUNCTION(Interp1One),ci,"One value between points (x, y), as Interpolate1D of an array.");
    reg("double MapValueBicubic(const Map &in map, double x, double y)",FH_SCRIPT_PTR_FUNCTION(MapBicubic),ci,"The value of a map at a coordinate, bicubic between the centres of the cells (Catmull-Rom; bilinear next to missing values).");
    reg("string VariogramFit(const array<double> &in x, const array<double> &in y, const array<double> &in values, const string &in model = \"auto\")",FH_SCRIPT_PTR_FUNCTION(VariogramFitS),ci,"The variogram of points fitted: model (spherical, exponential, gaussian, linear; auto: the best), nugget, sill and range.");
    reg("Table@ Kriging(const array<double> &in x, const array<double> &in y, const array<double> &in values, const array<double> &in at_x, const array<double> &in at_y, const string &in model = \"auto\", int neighbours = 16)",FH_SCRIPT_PTR_FUNCTION(KrigingS),ci,"Ordinary kriging of points at other points: a table of x, y, estimate, variance and sd (the uncertainty). The variogram is fitted (model auto: the best of spherical, exponential, gaussian, linear); the nearest neighbours of each point are used.");
    reg("Table@ Kriging1D(const array<double> &in x, const array<double> &in values, const array<double> &in at, const string &in model = \"auto\")",FH_SCRIPT_PTR_FUNCTION(Kriging1DS),ci,"Kriging of a series (x, values) at other x: a table of x, estimate, variance and sd.");
    reg("array<Map@>@ KrigingMaps(const array<double> &in x, const array<double> &in y, const array<double> &in values, const Map &in grid, const string &in model = \"auto\", int neighbours = 16)",FH_SCRIPT_PTR_FUNCTION(KrigingMapsS),ci,"Ordinary kriging of points to every cell of the grid of a map: the estimate and its standard deviation (the uncertainty). Quick for large grids (the nearest points of each cell, in parallel).");
    reg("array<Map@>@ CoKrigingMaps(const array<double> &in x, const array<double> &in y, const array<double> &in values, const Map &in secondary, const string &in model = \"auto\", int neighbours = 16)",FH_SCRIPT_PTR_FUNCTION(CoKrigingMapsS),ci,"Collocated cokriging: points of a variable and a map of a correlated one known everywhere (for example temperature and elevation); the estimate and its standard deviation on the grid of the secondary map. Where the correlation is strong the uncertainty is smaller than of kriging alone.");
    reg("double TimeSeconds(const string &in time)",FH_SCRIPT_PTR_FUNCTION(TimeSeconds),ct,"Seconds since 1970 of a date and time (2024-03-01, 2024-03-01 12:30, 2024-03-01T12:30:00); a number as it is; NaN when not a time.");
    reg("array<double>@ TimeSeconds(const array<string> &in times)",FH_SCRIPT_PTR_FUNCTION(TimesSeconds),ct,"Seconds since 1970 of dates and times.");
    reg("string TimeText(double seconds, bool with_time = true)",FH_SCRIPT_PTR_FUNCTION(TimeText),ct,"A time (seconds since 1970) as text: 2024-03-01 12:30:00.");
    reg("array<int>@ SeriesQualityFlags(const array<double> &in values, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(QualityFlagsS),ct,"Flags of suspicious values of sensor data: 0 ok, 1 missing (NaN or a code), 2 out of the range, 3 spike, 4 step, 5 flat. Options (separated by ;): codes=-9999,-999,9999,99999,999999 (values that mean missing), min=, max=, window=7 and spike=5 (a spike: further from the median of the window than 5 times the robust deviation; window=0: none), step= (the largest change per step), flat= (this many equal values; flat_zero=true: also zeros).");
    reg("array<double>@ SeriesClean(const array<double> &in values, const string &in options = \"\", const string &in replace = \"nan\")",FH_SCRIPT_PTR_FUNCTION(CleanS),ct,"The values with the suspicious ones (SeriesQualityFlags, the same options) replaced: replace=nan, interpolate (linear between good values) or a number such as 999999.");
    reg("array<double>@ CrossCorrelation(const array<double> &in x, const array<double> &in y, int max_lag = 10)",FH_SCRIPT_PTR_FUNCTION(CrossCorrS),ct,"The correlation of x with y shifted by lags from -max_lag to max_lag (y later than x for positive lags): the lag of the highest value is the delay between them.");
    reg("array<double>@ AutoCorrelation(const array<double> &in x, int max_lag = 10)",FH_SCRIPT_PTR_FUNCTION(AutoCorrS),ct,"The correlation of a series with itself shifted by 0 to max_lag steps.");
    reg("int SeriesPeriod(const array<double> &in x, int max_lag = 400)",FH_SCRIPT_PTR_FUNCTION(PeriodS),ct,"The period of a season (steps) from the autocorrelation (12 for months, 365 for days, 24 for hours of a day); 0 when there is none.");
    reg("Table@ SeriesForecast(const array<double> &in values, int horizon, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(ForecastS),ct,"A forecast of horizon steps with an uncertainty band: a table of step, mean, median, lower and upper. Options: method=ensemble (holtwinters: exponential smoothing with a damped trend and season; ar: autoregression without the season; analogues: what followed the most similar windows of the past, purely from the data; ensemble: all three), period=-1 (the season in steps; -1: found; 0: none), confidence=0.9, paths=500 (simulated futures), seed=1, min= (a lower bound such as 0).");
    reg("array<double>@ SeriesSynthetic(const array<double> &in values, int length, int period = -1, int seed = 1)",FH_SCRIPT_PTR_FUNCTION(SyntheticS),ct,"A synthetic series of any length like the data: the distribution of the values per phase of the season (period in steps; -1: found; 0: none) and their persistence (an autoregression); without the trend of the data.");
    reg("Table@ RainfallGenerator(const Table &in station, const string &in start, const string &in end, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(RainGeneratorS),ch,"Synthetic rain of a station for any period (start and end: dates): wet or dry by a Markov chain per month, the amounts by a gamma distribution per month, fitted to the station data (a table of time and rain). The steps are those of the data; options: time=, value= (the columns), wet=0.1 (the smallest wet amount), seed=1, join=24 (sums of steps: hourly to daily), split=24 (every step split by a random cascade: daily to hourly; alpha=0.5 the evenness of the parts; an assumption, not fitted), period= (without dates: a season of this many steps). Returns a table of time and rain.");
    reg("array<double>@ LMoments(const array<double> &in values)",FH_SCRIPT_PTR_FUNCTION(LMomentsS),ce,"The L-moments of the values: l1 (mean), l2 (scale), t3 (L-skewness) and t4 (L-kurtosis).");
    reg("Table@ AnnualMaxima(const array<string> &in times, const array<double> &in values)",FH_SCRIPT_PTR_FUNCTION(AnnualMaximaS),ce,"The largest value of every year: a table of year and maximum.");
    reg("array<double>@ PeaksOverThreshold(const array<double> &in values, double threshold, int separation = 1)",FH_SCRIPT_PTR_FUNCTION(PeaksS),ce,"The peaks of the runs above a threshold; runs separated by fewer than separation steps are one event.");
    reg("array<double>@ POTReturnLevels(const array<double> &in values, double years, double threshold, const array<double> &in periods, int separation = 1)",FH_SCRIPT_PTR_FUNCTION(POTS),ce,"Return levels from the peaks over a threshold of a record of years: the generalized Pareto distribution of the peaks (L-moments) and their yearly rate (Poisson).");
    reg("array<double>@ MEVReturnLevels(const array<string> &in times, const array<double> &in values, const array<double> &in periods, double threshold = 0, int separation = 1)",FH_SCRIPT_PTR_FUNCTION(MEVS),ce,"Return levels of the metastatistical extreme value distribution: a Weibull distribution of the events of each year (the values above the threshold), mixed over the years. Uses all events, not only the yearly maxima: steadier for short records.");
    reg("array<Map@>@ ExtremeParameterMaps(const string &in dist, const array<Map@> &in maxima)",FH_SCRIPT_PTR_FUNCTION(ParamMapsS),ce,"The parameters of a distribution (gev: location, scale, shape; gumbel: location, scale; others as DistFit) per cell of maps of yearly maxima. ReturnLevelMap gives the levels.");
    reg("Table@ IDFFromSeries(const array<string> &in times, const array<double> &in rain, const array<double> &in durations_h, const array<double> &in periods, const string &in dist = \"gumbel\")",FH_SCRIPT_PTR_FUNCTION(IDFS),ch,"Intensity-duration-frequency from a series of rain (mm per step): per duration the largest sum of each year, a distribution of extremes (gumbel, gev, ...), the intensities (mm/h) of the return periods: a table of duration_h and a column per period. ShermanFit gives the curve of a column.");
    reg("array<double>@ ShermanFit(const array<double> &in durations_h, const array<double> &in intensities)",FH_SCRIPT_PTR_FUNCTION(ShermanFitS),ch,"The Sherman curve i = a / (d + b)^n through intensities (mm/h) of durations (hours): a, b, n and r2.");
    reg("Table@ ChicagoStorm(double a, double b, double n, double hours, double step_minutes = 5, double peak = 0.5)",FH_SCRIPT_PTR_FUNCTION(ChicagoS),ch,"The design storm of the Chicago method (Keifer and Chu) from a Sherman curve i = a / (d + b)^n (mm/h, hours): a table of minutes, intensity (mm/h), depth and cumulative depth (mm); peak: its position (0 to 1).");
    reg("array<double>@ RunoffCN(const array<double> &in rain, double cn, double ia_ratio = 0.2)",FH_SCRIPT_PTR_FUNCTION(RunoffCNS),ch,"The effective rain (mm per step) of the SCS curve number method.");
    reg("array<double>@ UnitHydrograph(const string &in method, double area_km2, double step_h, double tc_h, double k_h = 1, double n = 3)",FH_SCRIPT_PTR_FUNCTION(UnitHydrographS),ch,"A unit hydrograph (m3/s per step for 1 mm of runoff): scs (the curvilinear SCS hydrograph, from the time of concentration), triangular, nash (n reservoirs of k hours) or reservoir (one of k hours).");
    reg("array<double>@ Hydrograph(const array<double> &in rain, double area_km2, double step_h, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(HydrographS),ch,"The discharge (m3/s) of a catchment for rain (mm per step): the effective rain (cn= the curve number, or loss= mm/h and coefficient=), a unit hydrograph (method=scs, triangular, nash, reservoir; tc= hours, or length= m and slope= for Kirpich; k=, n=) and base= flow.");
}
