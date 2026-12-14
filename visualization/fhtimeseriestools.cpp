// The tools of series (fhtimeseries.h): compiled once here.
#include <string>
#include <vector>
#include <sstream>
#include <cmath>
#include <numeric>
#include <filesystem>
#include "../common/registry/toolregistry.h"
#include "fhtimeseries.h"
#include "fhtables.h"
#include "fhgisutil.h"
#include "fhstatstools.h"
#include "fhextremes.h"
#include "fhdesignstorm.h"
#include "../algorithms/timeseries/timeseries.h"
#include "../algorithms/timeseries/hydrograph.h"

namespace
{

ToolParam Optional(ToolParam p) { p.optional = true; return p; }

// a table of a file: CSV or a spreadsheet
bool ReadTable(const std::string & file, FHTable & t, std::string & err)
{
    if(file.empty()) { err = "No file"; return false; }
    std::string f = fhtable::Path(file), ext = fhtable::Lower(std::filesystem::path(f).extension().string());
    std::map<std::string,std::string> o;
    return (ext == ".xlsx" || ext == ".xlsm" || ext == ".xls" || ext == ".ods")? fhtable::ReadSheet(f,t,o,err) : fhtable::ReadCsv(f,t,o,err);
}
// a column by its name or its number (from 1); -1: none
int ColumnOf(const FHTable & t, const std::string & c)
{
    int i = t.Col(c);
    if(i >= 0) return i;
    double n = fhtable::Num(c);
    return std::isfinite(n) && n >= 1 && n <= (double)(t.cols.size())? (int)(n) - 1 : -1;
}
// the times (seconds) and values of two columns; the time column empty: the steps 0, 1, 2, ...
bool SeriesOf(ToolContext & ctx, std::vector<double> & t, std::vector<double> & v, bool & dates, FHTable * keep = nullptr)
{
    FHTable tab;
    if(!ReadTable(ctx.args.GetText("file",""),tab,ctx.error)) return false;
    int ct = ctx.args.GetText("time","").empty()? -1 : ColumnOf(tab,ctx.args.GetText("time",""));
    int cv = ColumnOf(tab,ctx.args.GetText("column","2"));
    if(cv < 0) { ctx.error = "No column " + ctx.args.GetText("column","2") + " in the file"; return false; }
    if(!ctx.args.GetText("time","").empty() && ct < 0) { ctx.error = "No time column " + ctx.args.GetText("time","") + " in the file"; return false; }
    dates = false;
    for(size_t i = 0; i < tab.rows.size(); i++)
    {
        bool d = false;
        t.push_back(ct >= 0? fhts::ParseTime(tab.rows[i][(size_t)(ct)],&d) : (double)(i));
        dates = dates || d;
        v.push_back(fhtable::Num(tab.rows[i][(size_t)(cv)]));
    }
    if(keep) *keep = tab;
    if(v.empty()) { ctx.error = "No values in the file"; return false; }
    return true;
}
std::vector<ToolParam> SeriesParams(const char * what, std::vector<ToolParam> extra)
{
    std::vector<ToolParam> p = {ParamFile("file",std::string("A CSV or spreadsheet file with ") + what,"csv;txt;xlsx;ods"),
                                ParamText("time","The column of the dates and times (name or number from 1; empty: none)","1"),
                                ParamText("column","The column of the values (name or number from 1)","2")};
    p.insert(p.end(),extra.begin(),extra.end());
    return p;
}
bool WriteOut(ToolContext & ctx, const FHTable & t)
{
    std::string out = ctx.args.GetText("output","");
    if(out.empty()) return true;
    std::string err;
    if(!fhtable::WriteCsv(fhtable::Path(out),t,',',err)) { ctx.error = err; return false; }
    ctx.Log("written to " + out);
    return true;
}
std::string TimeLabel(double t, bool dates) { return dates? fhts::FormatTime(t,std::fmod(t,86400.0) != 0.0) : fhtable::Text(t); }

}

void FHRegisterTimeSeriesTools()
{
    using namespace fhgis;
    const std::string cs = "Statistics/Time series", ce = "Statistics/Extremes", ch = "Hydrology/Rainfall";
    ToolParam output = Optional(ParamFile("output","A CSV file to write (optional)","csv",true));

    Add("SeriesQuality","Quality of sensor data",cs,"Finds suspicious values of a time series (sensor data): missing codes (-9999, 999999, ...), values out of a plausible range, spikes (further from the median of a moving window than a number of robust deviations: a Hampel filter), jumps larger than a step and values stuck for a number of steps. They are replaced by NaN, a value (such as 999999) or by linear interpolation. The result counts each kind; the output file has the time, the value, the flag and the cleaned value.",
        {"quality","sensor","filter","outlier","spike","hampel","clean","flag","gap","suspicious","qc"},
        SeriesParams("the series",{ParamText("codes","Values that mean missing","-9999,-999,9999,99999,999999"),ParamText("min","The smallest plausible value (empty: none)",""),ParamText("max","The largest plausible value (empty: none)",""),
         ParamInteger("window","Half width of the window of the spike filter (0: none)",7,0,10000),ParamNumber("spike","A spike: this many robust deviations from the median",5.0,1.0,100.0),
         ParamText("step","The largest plausible change per step (empty: none)",""),ParamInteger("flat","Flat: this many equal values after each other (0: none)",0,0,1000000),
         ParamText("replace","The replacement: nan, interpolate or a number","nan"),output}),
        {},
        [](ToolContext & ctx)
        {
            std::vector<double> t, v;
            bool dates = false;
            if(!SeriesOf(ctx,t,v,dates)) return false;
            fhts::QualityOptions q;
            q.window = (int)(ctx.args.GetNumber("window",7)); q.spike = ctx.args.GetNumber("spike",5.0); q.flat = (int)(ctx.args.GetNumber("flat",0));
            q.codes = Numbers(ctx.args.GetText("codes",""));
            double mn = fhtable::Num(ctx.args.GetText("min","")), mx = fhtable::Num(ctx.args.GetText("max","")), st = fhtable::Num(ctx.args.GetText("step",""));
            if(std::isfinite(mn)) q.min = mn;
            if(std::isfinite(mx)) q.max = mx;
            if(std::isfinite(st)) q.max_step = st;
            std::vector<int> f = fhts::QualityFlags(v,q);
            std::string r = fhtable::Lower(ctx.args.GetText("replace","nan"));
            double rv = fhtable::Num(r);
            std::vector<double> clean = fhts::CleanSeries(v,f,std::isfinite(rv)? rv : NAN,r == "interpolate");
            size_t n[6] = {0,0,0,0,0,0};
            for(int x : f) n[std::clamp(x,0,5)]++;
            std::ostringstream o;
            o << v.size() << " values: " << n[0] << " ok, " << n[1] << " missing, " << n[2] << " out of range, " << n[3] << " spikes, " << n[4] << " steps, " << n[5] << " flat";
            ctx.result_text = o.str();
            ctx.Log(o.str());
            FHTable out;
            out.cols = {"time","value","flag","clean"};
            std::ostringstream csv;
            csv << "step,value,clean\n";
            for(size_t i = 0; i < v.size(); i++)
            {
                out.rows.push_back({TimeLabel(t[i],dates),fhtable::Text(v[i]),fhts::QualityName(f[i]),fhtable::Text(clean[i])});
                csv << i << "," << (f[i] == fhts::QMissing? std::string() : fhtable::Text(v[i])) << "," << fhtable::Text(clean[i]) << "\n";
            }
            fhstats::ShowChart("Quality of the series",csv.str(),"xlabel=step");
            return WriteOut(ctx,out);
        });

    Add("SeriesForecast","Forecast of a time series",cs,"A forecast of a time series with an uncertainty band, from the data alone: Holt-Winters (exponential smoothing with a damped trend and a season), a seasonal autoregression, analogues (what followed the most similar windows of the past) or the ensemble of the three. The season (12 for months, 365 for days, 24 for hours) is found from the autocorrelation or given. The band comes from simulated futures with the errors of the fit resampled. Also a synthetic series of any length with the distribution and persistence of the data.",
        {"forecast","prediction","time series","holt winters","exponential smoothing","autoregression","arima","analogues","uncertainty","synthetic","extrapolation"},
        SeriesParams("the series",{ParamInteger("horizon","Steps ahead",24,1,1000000),ParamChoice("method","The method",{"ensemble","holtwinters","ar","analogues","synthetic"},"ensemble"),
         ParamInteger("period","The season in steps (-1: found; 0: none)",-1,-1,100000),ParamNumber("confidence","Confidence of the band",0.9,0.5,0.999),
         ParamText("min","A lower bound (such as 0 for rain; empty: none)",""),ParamInteger("seed","Seed of the random numbers",1,0,1000000000),output}),
        {},
        [](ToolContext & ctx)
        {
            std::vector<double> t, v;
            bool dates = false;
            if(!SeriesOf(ctx,t,v,dates)) return false;
            int h = (int)(ctx.args.GetNumber("horizon",24)), period = (int)(ctx.args.GetNumber("period",-1));
            std::string m = ctx.args.GetText("method","ensemble");
            double step = fhts::TimeStep(t);
            double last = t.empty()? 0.0 : t.back();
            FHTable out;
            std::ostringstream csv;
            size_t n0 = v.size() > 500? v.size() - 500 : 0;
            if(m == "synthetic")
            {
                std::vector<double> s = fhts::SyntheticSeries(v,(size_t)(h),period,(unsigned)(ctx.args.GetNumber("seed",1)));
                if(s.empty()) { ctx.error = "At least 8 values"; return false; }
                out.cols = {"time","value"};
                csv << "step,data,synthetic\n";
                for(size_t i = n0; i < v.size(); i++) csv << i << "," << fhtable::Text(v[i]) << ",\n";
                for(size_t i = 0; i < s.size(); i++) { out.rows.push_back({TimeLabel(last + (double)(i + 1) * step,dates),fhtable::Text(s[i])}); csv << v.size() + i << ",," << s[i] << "\n"; }
                ctx.result_text = std::to_string(s.size()) + " synthetic values";
                fhstats::ShowChart("Synthetic series",csv.str(),"xlabel=step");
                return WriteOut(ctx,out);
            }
            double mn = fhtable::Num(ctx.args.GetText("min",""));
            fhts::Forecast f = fhts::ForecastSeries(v,h,period,m,ctx.args.GetNumber("confidence",0.9),500,(unsigned)(ctx.args.GetNumber("seed",1)),std::isfinite(mn)? mn : -INFINITY);
            if(f.mean.empty()) { ctx.error = f.info; return false; }
            ctx.Log(f.info);
            ctx.result_text = "one step error (RMSE) " + fhtable::Text(f.rmse) + "; " + f.info;
            out.cols = {"time","mean","median","lower","upper"};
            csv << "step,data,forecast,lower,upper\n";
            for(size_t i = n0; i < v.size(); i++) csv << i << "," << fhtable::Text(v[i]) << ",,,\n";
            for(size_t i = 0; i < f.mean.size(); i++)
            {
                out.rows.push_back({TimeLabel(last + (double)(i + 1) * step,dates),fhtable::Text(f.mean[i]),fhtable::Text(f.median[i]),fhtable::Text(f.lower[i]),fhtable::Text(f.upper[i])});
                csv << v.size() + i << ",," << f.mean[i] << "," << f.lower[i] << "," << f.upper[i] << "\n";
            }
            fhstats::ShowChart("Forecast",csv.str(),"xlabel=step");
            return WriteOut(ctx,out);
        });

    Add("StochasticRainfall","Stochastic rainfall generator",ch,"Synthetic rain of a station for any period: wet or dry by a Markov chain of the first order per month (the chance of rain after a dry and after a wet step), the amounts by a gamma distribution per month, both fitted to the station data. The steps are those of the data (daily data gives daily rain); sums of steps give a coarser series (hourly to daily); a random cascade splits every step into finer ones (daily to hourly; the evenness of the parts is assumed, not fitted). The result compares the yearly totals and wet fractions of the data and the synthetic series.",
        {"rainfall generator","weather generator","stochastic","synthetic rain","markov chain","gamma","station","precipitation","disaggregation","cascade"},
        SeriesParams("the rain of the station (time and amount)",{ParamText("start","The start of the synthetic series (date)","2030-01-01"),ParamText("end","The end (date)","2060-01-01"),
         ParamNumber("wet","The smallest wet amount",0.1,0.0,1000.0),ParamInteger("join","Sums of this many steps (1: none)",1,1,100000),ParamInteger("split","Each step split in this many (1: none)",1,1,1000),
         ParamNumber("alpha","Evenness of the split parts (low: uneven)",0.5,0.01,100.0),ParamInteger("seed","Seed of the random numbers",1,0,1000000000),output}),
        {},
        [](ToolContext & ctx)
        {
            std::vector<double> t, v;
            bool dates = false;
            if(!SeriesOf(ctx,t,v,dates)) return false;
            if(!dates) { ctx.error = "The time column needs dates (the months of the seasons)"; return false; }
            fhts::RainModel md = fhts::FitRain(t,v,ctx.args.GetNumber("wet",0.1),true);
            double t0 = fhts::ParseTime(ctx.args.GetText("start","")), t1 = fhts::ParseTime(ctx.args.GetText("end",""));
            if(!std::isfinite(t0) || !std::isfinite(t1) || t1 <= t0) { ctx.error = "start and end: dates with the end after the start"; return false; }
            int split = (int)(ctx.args.GetNumber("split",1)), join = (int)(ctx.args.GetNumber("join",1));
            size_t steps = (size_t)(std::ceil((t1 - t0) / md.step));
            std::vector<double> r = fhts::GenerateRain(md,t0,steps,(unsigned)(ctx.args.GetNumber("seed",1)),split,ctx.args.GetNumber("alpha",0.5),join);
            double dt = md.step / std::max(1,split) * std::max(1,join);
            FHTable out;
            out.cols = {"time","rain"};
            double tot = 0, wet = 0, otot = 0, owet = 0, on = 0;
            for(size_t i = 0; i < r.size(); i++) { out.rows.push_back({TimeLabel(t0 + (double)(i) * dt,true),fhtable::Text(r[i])}); tot += r[i]; wet += r[i] >= md.wet; }
            for(double a : v) if(std::isfinite(a) && a >= 0) { otot += a; owet += a >= md.wet; on++; }
            double yd = on * md.step / (365.25 * 86400.0), ys = (double)(r.size()) * dt / (365.25 * 86400.0);
            std::ostringstream o;
            o << "data: " << fhtable::Text(std::round(otot / std::max(1e-9,yd))) << " per year, wet " << fhtable::Text(std::round(100.0 * owet / std::max(1.0,on))) << " % of the steps; synthetic: "
              << fhtable::Text(std::round(tot / std::max(1e-9,ys))) << " per year, wet " << fhtable::Text(std::round(100.0 * wet / std::max<size_t>(1,r.size()))) << " % (" << r.size() << " steps of " << fhtable::Text(dt / 3600.0) << " h)";
            ctx.result_text = o.str();
            ctx.Log(o.str());
            //the monthly means of the data and the synthetic series
            std::vector<double> md_o(12,0), mc_o(12,0), md_s(12,0), mc_s(12,0);
            for(size_t i = 0; i < v.size(); i++) if(std::isfinite(v[i]) && v[i] >= 0) { int m = fhts::MonthOf(t[i]) - 1; md_o[(size_t)m] += v[i]; mc_o[(size_t)m]++; }
            for(size_t i = 0; i < r.size(); i++) { int m = fhts::MonthOf(t0 + (double)(i) * dt) - 1; md_s[(size_t)m] += r[i]; mc_s[(size_t)m]++; }
            std::ostringstream csv;
            csv << "month,data,synthetic\n";
            for(int m = 0; m < 12; m++) csv << m + 1 << "," << md_o[(size_t)m] / std::max(1.0,mc_o[(size_t)m]) * (md.step / dt) << "," << md_s[(size_t)m] / std::max(1.0,mc_s[(size_t)m]) << "\n";
            fhstats::ShowChart("Rain per step by month",csv.str(),"bars;xlabel=month;ylabel=mean per step");
            return WriteOut(ctx,out);
        });

    Add("ExtremeValues","Extreme values of a time series",ce,"Return levels of a full time series: the yearly maxima with a distribution of extremes (gev, gumbel; L-moments), the peaks over a threshold (generalized Pareto distribution of the peaks and a Poisson rate per year; peaks closer than a separation are one event), or the metastatistical extreme value distribution (MEV: a Weibull distribution of the events of each year, mixed over the years; steadier for short records). FrequencyAnalysis compares more distributions for a list of maxima.",
        {"extreme value","return period","return level","gev","gumbel","peaks over threshold","pot","gpd","poisson","mev","metastatistical","annual maxima","l-moments"},
        SeriesParams("the series (time and value)",{ParamChoice("method","The method",{"annual maxima gev","annual maxima gumbel","peaks over threshold","mev"},"annual maxima gev"),
         ParamText("threshold","The threshold (peaks over threshold, mev; empty: the 98th percentile, mev: 0)",""),ParamInteger("separation","Steps between independent peaks",1,1,100000),
         ParamText("periods","Return periods (years)","2,5,10,25,50,100,250,500"),output}),
        {},
        [](ToolContext & ctx)
        {
            std::vector<double> t, v;
            bool dates = false;
            if(!SeriesOf(ctx,t,v,dates)) return false;
            if(!dates) { ctx.error = "The time column needs dates (the years)"; return false; }
            std::vector<double> T = Numbers(ctx.args.GetText("periods","2,5,10,25,50,100"));
            std::string m = ctx.args.GetText("method","annual maxima gev");
            int sep = (int)(ctx.args.GetNumber("separation",1));
            double thr = fhtable::Num(ctx.args.GetText("threshold",""));
            std::vector<double> lev;
            std::string info;
            std::vector<double> ys, mx;
            fhts::AnnualMaxima(t,v,ys,mx,0.5);
            if(m.rfind("annual",0) == 0)
            {
                std::string dn = m == "annual maxima gumbel"? "gumbel" : "gev", err;
                fhdist::Dist d = fhdist::Fit(dn,mx,err);
                if(!d.ok) { ctx.error = err.empty()? "No fit of " + dn : err; return false; }
                for(double x : T) lev.push_back(fhdist::ReturnLevel(d,x));
                info = std::to_string(mx.size()) + " yearly maxima, " + dn + " (" + fhdist::Names(dn) + "):";
                for(double p : d.p) info += " " + fhtable::Text(p);
            }else if(m == "peaks over threshold")
            {
                if(!std::isfinite(thr))
                {
                    std::vector<double> s;
                    for(double a : v) if(std::isfinite(a)) s.push_back(a);
                    std::sort(s.begin(),s.end());
                    thr = fhts::SortedQuantile(s,0.98);
                }
                double years = (fhts::TimeStep(t) * (double)(v.size())) / (365.25 * 86400.0);
                fhdist::Dist d;
                double rate = 0;
                lev = fhext::POTLevels(v,years,thr,sep,T,ctx.error,&d,&rate);
                if(lev.empty()) return false;
                info = "threshold " + fhtable::Text(thr) + ", " + fhtable::Text(rate) + " peaks per year; generalized Pareto of the excesses:";
                for(double p : d.p) info += " " + fhtable::Text(p);
            }else
            {
                lev = fhext::MEVLevels(t,v,std::isfinite(thr)? thr : 0.0,sep,T,ctx.error,&info);
                if(lev.empty()) return false;
                info = "MEV: " + info;
            }
            ctx.Log(info);
            FHTable out;
            out.cols = {"return_period","level"};
            std::ostringstream csv, txt;
            csv << "return period (years),level,yearly maxima\n";
            for(size_t i = 0; i < T.size(); i++) { out.rows.push_back({fhtable::Text(T[i]),fhtable::Text(lev[i])}); csv << T[i] << "," << lev[i] << ",\n"; txt << T[i] << ": " << fhtable::Text(lev[i]) << "  "; }
            std::sort(mx.begin(),mx.end());
            for(size_t i = 0; i < mx.size(); i++) { double p = (i + 1 - 0.44) / (mx.size() + 0.12); csv << 1 / (1 - p) << ",," << mx[i] << "\n"; }
            fhstats::ShowChart("Extreme values",csv.str(),"logx;points;xlabel=return period (years);ylabel=level");
            ctx.result_text = txt.str();
            return WriteOut(ctx,out);
        });

    Add("GridExtremes","Extremes of maps of yearly maxima",ce,"For maps of yearly maxima (one map per year, the same grid): per cell a distribution of extremes fitted by L-moments (gev, gumbel, ...) and its levels of return periods, as maps; also the maps of the parameters (gev: location, scale, shape).",
        {"gev","gumbel","return level","grid","maps","annual maxima","extreme value","climate","rain","per cell"},
        {ParamText("maxima","The maps of the yearly maxima (names separated by ,)",""),ParamChoice("dist","The distribution",{"gev","gumbel","gpd","pearson3","logpearson3","lognormal","gamma","weibull"},"gev"),
         ParamText("periods","Return periods (years)","10,100"),ParamBool("parameters","Also the maps of the parameters",true)},
        {ToolOutput("levels","Map","The levels of the return periods")},
        [](ToolContext & ctx)
        {
            std::vector<const GeoMapf *> m = MapsOfNames(ctx.args.GetText("maxima",""),ctx.error);
            if(!ctx.error.empty()) return false;
            if(m.size() < 3) { ctx.error = "At least 3 maps of yearly maxima"; return false; }
            for(const GeoMapf * x : m) if(x->nrRows() != m[0]->nrRows() || x->nrCols() != m[0]->nrCols()) { ctx.error = "The maps need the same rows and columns"; return false; }
            std::string dn = ctx.args.GetText("dist","gev");
            std::vector<double> T = Numbers(ctx.args.GetText("periods","10,100"));
            bool params = ctx.args.GetBool("parameters",true);
            int np = fhdist::NParams(dn), R = m[0]->nrRows(), C = m[0]->nrCols();
            std::vector<GeoMapf *> lev, par;
            for(size_t k = 0; k < T.size(); k++) lev.push_back(NewMV(m[0]));
            if(params) for(int k = 0; k < np; k++) par.push_back(NewMV(m[0]));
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
                    fhdist::Dist d = fhdist::Fit(dn,v,err);
                    if(!d.ok) continue;
                    for(size_t k = 0; k < T.size(); k++) { double y = fhdist::ReturnLevel(d,T[k]); if(std::isfinite(y)) lev[k]->data[r][c] = (float)(y); }
                    for(size_t k = 0; k < par.size() && k < d.p.size(); k++) par[k]->data[r][c] = (float)(d.p[k]);
                }
            }
            for(size_t k = 0; k < T.size(); k++) ctx.Output(lev[k],"level_" + fhtable::Text(T[k]),"The level of a return period of " + fhtable::Text(T[k]) + " years (" + dn + ")","GridExtremes");
            std::vector<std::string> pn;
            {
                std::stringstream ss(fhdist::Names(dn));
                std::string p;
                while(std::getline(ss,p,',')) { size_t a = p.find_first_not_of(' '); pn.push_back(a == std::string::npos? p : p.substr(a)); }
            }
            for(size_t k = 0; k < par.size(); k++) ctx.Output(par[k],dn + "_" + (k < pn.size()? pn[k].substr(0,pn[k].find(' ')) : std::to_string(k + 1)),"A parameter of the " + dn + " distribution per cell","GridExtremes");
            ctx.result_text = std::to_string(m.size()) + " years, " + std::to_string(T.size()) + " return periods";
            return true;
        });

    Add("IDFCurves","Intensity-duration-frequency curves",ch,"IDF curves from a series of rain (amount per step, with dates): per duration the largest sum of each year, a distribution of extremes (gumbel or gev, L-moments), the intensities (mm/h) of return periods and a Sherman curve i = a / (d + b)^n per return period (for design storms: DesignStorm, ChicagoStorm in scripts).",
        {"idf","intensity duration frequency","rain","design storm","sherman","return period","gumbel","gev","annual maxima"},
        SeriesParams("the rain (time and amount per step)",{ParamText("durations","Durations (hours)","0.25,0.5,1,2,3,6,12,24"),ParamText("periods","Return periods (years)","2,5,10,25,50,100"),
         ParamChoice("dist","The distribution",{"gumbel","gev"},"gumbel"),output}),
        {},
        [](ToolContext & ctx)
        {
            std::vector<double> t, v;
            bool dates = false;
            if(!SeriesOf(ctx,t,v,dates)) return false;
            if(!dates) { ctx.error = "The time column needs dates"; return false; }
            std::vector<double> T = Numbers(ctx.args.GetText("periods","2,5,10,25,50,100"));
            fhext::IDF r = fhext::IDFOf(t,v,Numbers(ctx.args.GetText("durations","1,2,6,24")),T,ctx.args.GetText("dist","gumbel"),ctx.error);
            if(r.durations.empty()) return false;
            FHTable out;
            out.cols = {"duration_h"};
            for(double x : T) out.cols.push_back("T" + fhtable::Text(x));
            std::ostringstream csv, txt;
            csv << "duration (h)";
            for(double x : T) csv << "," << fhtable::Text(x) << " years";
            csv << "\n";
            for(size_t i = 0; i < r.durations.size(); i++)
            {
                std::vector<std::string> row = {fhtable::Text(r.durations[i])};
                csv << r.durations[i];
                for(double x : r.intensity[i]) { row.push_back(fhtable::Text(x)); csv << "," << x; }
                out.rows.push_back(row);
                csv << "\n";
            }
            txt << r.years.size() << " years; Sherman i = a / (d + b)^n:";
            for(size_t k = 0; k < T.size(); k++)
            {
                std::vector<double> in;
                for(size_t i = 0; i < r.durations.size(); i++) in.push_back(r.intensity[i][k]);
                FHSherman s = FHFitSherman(r.durations,in);
                txt << "\n  T " << fhtable::Text(T[k]) << ": a " << fhtable::Text(s.a) << ", b " << fhtable::Text(s.b) << ", n " << fhtable::Text(s.n) << " (r2 " << fhtable::Text(s.r2) << ")";
            }
            ctx.Log(txt.str());
            ctx.result_text = txt.str();
            fhstats::ShowChart("IDF curves",csv.str(),"logx;logy;xlabel=duration (h);ylabel=intensity (mm/h)");
            return WriteOut(ctx,out);
        });

    Add("Hydrograph","Hydrograph of a catchment",ch,"The discharge of a catchment for rain: the effective rain of the SCS curve number (or a constant loss and a runoff coefficient) and a unit hydrograph: SCS (curvilinear, from the time of concentration), triangular, Nash (a cascade of reservoirs) or one linear reservoir. The rain: a CSV series (mm per step), or a Chicago design storm of a Sherman curve.",
        {"hydrograph","unit hydrograph","scs","curve number","nash","linear reservoir","rainfall runoff","discharge","chicago","design storm","peak flow"},
        {Optional(ParamFile("file","A CSV file with the rain (mm per step; empty: a Chicago design storm)","csv;txt;xlsx;ods")),ParamText("column","The column of the rain (name or number from 1)","2"),
         ParamNumber("step","The step of the rain (minutes)",10.0,0.1,10000.0),
         ParamNumber("a","Chicago storm: Sherman a (mm/h)",40.0,0.0),ParamNumber("b","Chicago storm: Sherman b (hours)",0.3,0.0),ParamNumber("n","Chicago storm: Sherman n",0.75,0.01,0.99),ParamNumber("hours","Chicago storm: duration (hours)",3.0,0.1,240.0),
         ParamNumber("area","The area of the catchment (km2)",10.0,0.0001,1e7),ParamChoice("method","The unit hydrograph",{"scs","triangular","nash","reservoir"},"scs"),
         ParamNumber("tc","Time of concentration (hours; 0: Kirpich from length and slope)",1.0,0.0,1000.0),ParamNumber("length","Length of the main channel (m; for Kirpich)",5000.0,1.0),ParamNumber("slope","Slope of the main channel (m/m)",0.01,1e-5,1.0),
         ParamNumber("k","Nash, reservoir: k (hours)",1.0,0.01,1000.0),ParamNumber("reservoirs","Nash: number of reservoirs",3.0,1.0,50.0),
         ParamNumber("cn","Curve number (0: loss and coefficient instead)",75.0,0.0,100.0),ParamNumber("loss","Loss (mm/h)",0.0,0.0),ParamNumber("coefficient","Runoff coefficient",1.0,0.0,1.0),ParamNumber("base","Base flow (m3/s)",0.0,0.0),output},
        {},
        [](ToolContext & ctx)
        {
            double step_h = ctx.args.GetNumber("step",10.0) / 60.0;
            std::vector<double> rain;
            std::string file = ctx.args.GetText("file","");
            if(!file.empty())
            {
                FHTable tab;
                if(!ReadTable(file,tab,ctx.error)) return false;
                int c = ColumnOf(tab,ctx.args.GetText("column","2"));
                if(c < 0) { ctx.error = "No column " + ctx.args.GetText("column","2"); return false; }
                for(const auto & r : tab.rows) { double x = fhtable::Num(r[(size_t)c]); rain.push_back(std::isfinite(x)? x : 0.0); }
            }else
            {
                FHSherman s;
                s.a = ctx.args.GetNumber("a",40.0); s.b = ctx.args.GetNumber("b",0.3); s.n = ctx.args.GetNumber("n",0.75);
                FHDesignStorm d = FHChicagoStorm(s,ctx.args.GetNumber("hours",3.0),step_h * 60.0,0.5);
                for(const FHHyetoStep & h : d.steps) rain.push_back(h.depth);
            }
            if(rain.empty()) { ctx.error = "No rain"; return false; }
            double cn = ctx.args.GetNumber("cn",75.0);
            std::vector<double> e = cn > 0? fhts::RunoffCN(rain,cn) : fhts::RunoffLoss(rain,step_h,ctx.args.GetNumber("loss",0.0),ctx.args.GetNumber("coefficient",1.0));
            double tc = ctx.args.GetNumber("tc",1.0);
            if(!(tc > 0)) tc = fhts::KirpichTc(ctx.args.GetNumber("length",5000.0),ctx.args.GetNumber("slope",0.01));
            double area = ctx.args.GetNumber("area",10.0);
            std::vector<double> uh = fhts::UnitHydrograph(ctx.args.GetText("method","scs"),area,step_h,tc,ctx.args.GetNumber("k",1.0),ctx.args.GetNumber("reservoirs",3.0));
            std::vector<double> q = fhts::Convolve(e,uh,ctx.args.GetNumber("base",0.0));
            double P = 0, R = 0, qp = 0, tp = 0;
            for(double x : rain) P += x;
            for(double x : e) R += x;
            for(size_t i = 0; i < q.size(); i++) if(q[i] > qp) { qp = q[i]; tp = (double)(i + 1) * step_h; }
            std::ostringstream o;
            o << "rain " << fhtable::Text(std::round(P * 10) / 10) << " mm, runoff " << fhtable::Text(std::round(R * 10) / 10) << " mm, peak " << fhtable::Text(std::round(qp * 100) / 100) << " m3/s after " << fhtable::Text(std::round(tp * 100) / 100) << " h (tc " << fhtable::Text(std::round(tc * 100) / 100) << " h)";
            ctx.result_text = o.str();
            ctx.Log(o.str());
            FHTable out;
            out.cols = {"hours","rain_mm","runoff_mm","discharge_m3s"};
            std::ostringstream csv;
            csv << "hours,discharge (m3/s),rain (mm)\n";
            for(size_t i = 0; i < q.size(); i++)
            {
                double r = i < rain.size()? rain[i] : 0.0, ef = i < e.size()? e[i] : 0.0;
                out.rows.push_back({fhtable::Text((double)(i + 1) * step_h),fhtable::Text(r),fhtable::Text(ef),fhtable::Text(q[i])});
                csv << (double)(i + 1) * step_h << "," << q[i] << "," << r << "\n";
            }
            fhstats::ShowChart("Hydrograph",csv.str(),"xlabel=hours;ylabel=m3/s;y2=rain (mm);bars=rain (mm);y2label=mm");
            return WriteOut(ctx,out);
        });

    Add("CorrelationMatrix","Correlation of columns",cs,"The correlation of every two numeric columns of a table (CSV or spreadsheet): Pearson (straight lines), Spearman (ranks: any rising or falling relation) or Kendall; and the lag with the highest correlation of every pair (cross correlation up to a number of steps, for series in time).",
        {"correlation","pearson","spearman","kendall","matrix","cross correlation","lag","table","columns","relation"},
        {ParamFile("file","A CSV or spreadsheet file","csv;txt;xlsx;ods"),ParamChoice("method","The correlation",{"pearson","spearman","kendall"},"pearson"),ParamInteger("max_lag","Lags of the cross correlation (0: none)",0,0,100000),output},
        {},
        [](ToolContext & ctx)
        {
            FHTable tab;
            if(!ReadTable(ctx.args.GetText("file",""),tab,ctx.error)) return false;
            std::vector<int> num;
            for(int c = 0; c < (int)(tab.cols.size()); c++) if(fhtable::Numeric(tab,c)) num.push_back(c);
            if(num.size() < 2) { ctx.error = "At least 2 numeric columns"; return false; }
            std::vector<std::vector<double>> v(num.size());
            for(size_t k = 0; k < num.size(); k++) for(const auto & r : tab.rows) v[k].push_back(fhtable::Num(r[(size_t)(num[k])]));
            std::string m = ctx.args.GetText("method","pearson");
            int lag = (int)(ctx.args.GetNumber("max_lag",0));
            auto rank = [](const std::vector<double> & a)
            {
                std::vector<size_t> idx(a.size());
                std::iota(idx.begin(),idx.end(),0);
                // missing values last: a NaN in the comparison breaks the sort, and a run of NaN never ends as ties
                std::sort(idx.begin(),idx.end(),[&](size_t i, size_t j) { bool fi = std::isfinite(a[i]), fj = std::isfinite(a[j]); return fi != fj? fi : (fi && a[i] < a[j]); });
                std::vector<double> r(a.size(),NAN);
                for(size_t k = 0; k < idx.size();)
                {
                    if(!std::isfinite(a[idx[k]])) break;
                    size_t j = k + 1;
                    while(j < idx.size() && a[idx[j]] == a[idx[k]]) j++;
                    for(size_t q = k; q < j; q++) r[idx[q]] = 0.5 * (double)(k + j - 1);
                    k = j;
                }
                return r;
            };
            auto corr = [&](const std::vector<double> & a, const std::vector<double> & b) -> double
            {
                if(m == "kendall")
                {
                    double cc = 0, d = 0, tx = 0, ty = 0;
                    size_t n = std::min<size_t>(a.size(),4000);
                    for(size_t i = 0; i < n; i++) for(size_t j = i + 1; j < n; j++)
                    {
                        if(!std::isfinite(a[i]) || !std::isfinite(a[j]) || !std::isfinite(b[i]) || !std::isfinite(b[j])) continue;
                        double x = a[i] - a[j], y = b[i] - b[j];
                        if(x == 0 && y == 0) continue;
                        if(x == 0) { tx++; continue; }
                        if(y == 0) { ty++; continue; }
                        if(x * y > 0) cc++; else d++;
                    }
                    double den = std::sqrt((cc + d + tx) * (cc + d + ty));
                    return den > 0? (cc - d) / den : NAN;
                }
                if(m == "spearman") return fhts::Pearson(rank(a),rank(b));
                return fhts::Pearson(a,b);
            };
            FHTable out;
            out.cols = {"column"};
            for(int c : num) out.cols.push_back(tab.cols[(size_t)c]);
            std::ostringstream txt;
            for(size_t a = 0; a < num.size(); a++)
            {
                std::vector<std::string> row = {tab.cols[(size_t)(num[a])]};
                for(size_t b = 0; b < num.size(); b++)
                {
                    double r = a == b? 1.0 : corr(v[a],v[b]);
                    row.push_back(fhtable::Text(std::round(r * 1000.0) / 1000.0));
                    if(b > a) txt << tab.cols[(size_t)(num[a])] << " ~ " << tab.cols[(size_t)(num[b])] << ": " << fhtable::Text(std::round(r * 1000.0) / 1000.0);
                    if(b > a && lag > 0)
                    {
                        std::vector<double> cc = fhts::CrossCorrelation(v[a],v[b],lag);
                        int best = 0;
                        double rb = -2;
                        for(int k = 0; k < (int)(cc.size()); k++) if(std::isfinite(cc[(size_t)k]) && cc[(size_t)k] > rb) { rb = cc[(size_t)k]; best = k - lag; }
                        txt << " (highest " << fhtable::Text(std::round(rb * 1000.0) / 1000.0) << " at a lag of " << best << ")";
                    }
                    if(b > a) txt << "\n";
                }
                out.rows.push_back(row);
            }
            ctx.Log(txt.str());
            ctx.result_text = txt.str();
            return WriteOut(ctx,out);
        });
}
