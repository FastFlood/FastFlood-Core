// The registration of the tools of fhstatsextra.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhstatsextra.h"

void FHRegisterFrequencyTool()
{
    using namespace fhgis;
    Add("FrequencyAnalysis","Frequency analysis (return periods)","Statistics","Return periods of a series of yearly maxima (or peaks over a threshold with gpd): the distributions are fitted (L-moments for the distributions of extremes) and compared (AIC, Kolmogorov-Smirnov, Anderson-Darling, probability plot correlation); the return levels with confidence bounds (parametric bootstrap) of the best one, or the one chosen. Values: numbers separated by commas or spaces, or a CSV file with a column. The result lists all, and a chart shows the levels and the values (Gringorten plotting positions).",
        {"frequency analysis","return period","return level","gev","gumbel","pearson","log pearson","extreme value","flood frequency","idf","annual maxima","distribution"},
        {ParamText("values","The values (numbers), or empty with a file",""),[](){ ToolParam p = ParamFile("file","A CSV file with the values","csv;txt"); p.optional = true; return p; }(),ParamText("column","The column of the CSV file (name or number from 1)","1"),
         ParamChoice("distribution","The distribution (best: the lowest AIC)",{"best","gev","gumbel","pearson3","logpearson3","lognormal","gamma","weibull","normal","exponential","gpd"},"best"),
         ParamText("periods","Return periods (years)","2,5,10,25,50,100,250,500,1000"),ParamNumber("confidence","Confidence of the bounds",0.9,0.0,0.999),ParamInteger("samples","Samples of the bootstrap",1000,0,100000)},
        {},
        [](ToolContext & ctx)
        {
            std::vector<double> x = Numbers(ctx.args.GetText("values",""));
            std::string file = ctx.args.GetText("file","");
            if(x.empty() && !file.empty())
            {
                std::ifstream in(fhutf8::U8Path(file));
                if(!in) { ctx.error = "Can not read " + file; return false; }
                std::string line, col = ctx.args.GetText("column","1");
                int ci = -1;
                bool first = true;
                while(std::getline(in,line))
                {
                    std::vector<std::string> f;
                    std::stringstream ss(line);
                    std::string t;
                    char sep = line.find(';') != std::string::npos? ';' : (line.find('\t') != std::string::npos? '\t' : ',');
                    while(std::getline(ss,t,sep)) { t.erase(0,t.find_first_not_of(" \"\r")); t.erase(t.find_last_not_of(" \"\r") + 1); f.push_back(t); }
                    if(first)
                    {
                        first = false;
                        for(size_t i = 0; i < f.size(); i++) if(f[i] == col) ci = (int)(i);
                        if(ci < 0) ci = std::max(0,std::atoi(col.c_str()) - 1);
                        char * e = nullptr;
                        if((size_t)(ci) < f.size()) { double v = std::strtod(f[(size_t)(ci)].c_str(),&e); if(e != f[(size_t)(ci)].c_str() && std::isfinite(v)) x.push_back(v); }
                        continue;
                    }
                    if((size_t)(ci) >= f.size()) continue;
                    char * e = nullptr;
                    double v = std::strtod(f[(size_t)(ci)].c_str(),&e);
                    if(e != f[(size_t)(ci)].c_str() && std::isfinite(v)) x.push_back(v);
                }
            }
            if(x.size() < 5) { ctx.error = "At least 5 values (values=... or file=...)"; return false; }
            std::vector<fhdist::Compared> cmp = fhdist::Compare(x,fhdist::All());
            std::string dn = ctx.args.GetText("distribution","best");
            fhdist::Dist d;
            if(dn == "best") { if(cmp.empty() || !cmp[0].d.ok) { ctx.error = "No distribution fits"; return false; } d = cmp[0].d; }
            else { std::string err; d = fhdist::Fit(dn,x,err); if(!d.ok) { ctx.error = err; return false; } }
            std::vector<double> T = Numbers(ctx.args.GetText("periods","2,5,10,25,50,100"));
            std::vector<double> lo, hi;
            std::string err;
            int samples = (int)(ctx.args.GetNumber("samples",1000));
            bool bounds = samples > 0 && fhdist::Bounds(d.name,x,T,ctx.args.GetNumber("confidence",0.9),samples,1,lo,hi,err);
            std::ostringstream o;
            o << x.size() << " values; " << d.name << " (" << fhdist::Names(d.name) << "):";
            for(double v : d.p) o << " " << v;
            o << "\nreturn period (years), level" << (bounds? ", lower, upper" : "") << "\n";
            for(size_t i = 0; i < T.size(); i++) { o << T[i] << ", " << fhdist::ReturnLevel(d,T[i]); if(bounds) o << ", " << lo[i] << ", " << hi[i]; o << "\n"; }
            o << "\nthe distributions, best first:\n" << fhstx::CompareText(x,fhdist::All());
            ctx.Log(o.str());
            char b[200];
            std::snprintf(b,sizeof(b),"%s: 100-year level %.4g",d.name.c_str(),fhdist::ReturnLevel(d,100.0));
            ctx.result_text = b;
            //the chart: the fitted levels (and bounds) and the values at their plotting positions
            std::vector<double> s = x;
            std::sort(s.begin(),s.end());
            std::ostringstream csv;
            csv << "return period (years)," << d.name << (bounds? ",lower,upper" : "") << ",values\n";
            for(double t = 1.01; t <= 1000.0; t *= 1.15)
            {
                csv << t << "," << fhdist::ReturnLevel(d,t);
                if(bounds) csv << ",,";
                csv << ",\n";
            }
            if(bounds) for(size_t i = 0; i < T.size(); i++) csv << T[i] << ",," << lo[i] << "," << hi[i] << ",\n";
            for(size_t i = 0; i < s.size(); i++) { double p = (i + 1 - 0.44) / (s.size() + 0.12); csv << 1 / (1 - p) << ",," << (bounds? ",," : "") << s[i] << "\n"; }
            fhstats::ShowChart("Frequency analysis",csv.str(),"logx;xlabel=return period (years);ylabel=level");
            return true;
        });
}
