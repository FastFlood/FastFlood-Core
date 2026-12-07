// The registration of the tools of fhseriestools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhseriestools.h"

void FHRegisterSeriesTools()
{
    using namespace fhgis;
    const std::string cat = "Statistics/Series";
    Add("SeriesStatistics","Statistics of a series of maps",cat,"A statistic per cell over a series of maps (as r.series): average, median, minimum, maximum, range, stddev, variance, sum, count, slope, offset and r2 of the trend (over the positions, or the x values), count_above (maps above the threshold), first_above (the number of the first map above it), min_index and max_index (the number of the map of the minimum or maximum), quantile, gdd (growing degree days above the threshold as base, limited at upper: r.series.accumulate).",
        {"r.series","time series","trend","per cell","stack","growing degree days","exceedance","ensemble"},
        {ParamText("maps","The maps (names, separated by commas)",""),ParamChoice("method","The statistic",{"average","median","minimum","maximum","range","stddev","variance","sum","count","slope","offset","r2","count_above","first_above","min_index","max_index","quantile","gdd"},"average"),
         ParamText("x","Positions of the maps for the trend (for example years; empty: 1, 2, ...)",""),ParamNumber("threshold","Threshold (count_above, first_above) or base (gdd)",0.0),ParamNumber("upper","Upper limit for gdd",30.0),ParamNumber("quantile","The quantile (0 to 1)",0.5,0.0,1.0)},
        {ToolOutput("statistic","Map","The statistic")},
        [](ToolContext & ctx)
        {
            std::string err;
            std::vector<const GeoMapf *> maps = MapsOfNames(ctx.args.GetText("maps",""),err);
            if(!err.empty()) { ctx.error = err; return false; }
            if(maps.empty()) { ctx.error = "No maps"; return false; }
            for(auto * m : maps) if(!SameGrid(m,maps[0])) { ctx.error = "The maps need the same rows and columns"; return false; }
            std::vector<double> x = Numbers(ctx.args.GetText("x",""));
            if(!x.empty() && x.size() != maps.size()) { ctx.error = "Give one x value per map"; return false; }
            std::string m = ctx.args.GetText("method","average");
            ctx.Output(fhseries::Series(maps,m,x,ctx.args.GetNumber("threshold",0.0),ctx.args.GetNumber("upper",30.0),ctx.args.GetNumber("quantile",0.5)),"statistic","Series " + m,"SeriesStatistics");
            return true;
        });
    Add("FuzzyMembership","Fuzzy membership",cat,"Scales a map to a membership between 0 and 1 (as r.fuzzy) for multi criteria analysis: linear, sigmoid or J shaped from a (0) to b (1), staying 1 to c and falling to 0 at d (side both), only rising (increasing) or only falling from a to b (decreasing); gaussian around b with width c.",
        {"fuzzy","membership","r.fuzzy","standardize","criteria","suitability"},
        {ParamData("map","The map","Map"),ParamChoice("shape","The shape",{"linear","sigmoid","jshaped","gaussian"},"linear"),ParamChoice("side","Rising, falling or both",{"increasing","decreasing","both"},"increasing"),
         ParamNumber("a","Start of the rise",0.0),ParamNumber("b","Full membership (or the middle of gaussian)",1.0),ParamNumber("c","End of full membership (or the width of gaussian)",2.0),ParamNumber("d","End of the fall",3.0)},
        {ToolOutput("membership","Map","Membership 0 to 1")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"map","map");
            if(m == nullptr) return false;
            GeoMapf * o = NewMV(m);
            std::string sh = ctx.args.GetText("shape","linear"), side = ctx.args.GetText("side","increasing");
            double a = ctx.args.GetNumber("a",0.0), b = ctx.args.GetNumber("b",1.0), c = ctx.args.GetNumber("c",2.0), d = ctx.args.GetNumber("d",3.0);
            for(int r = 0; r < m->nrRows(); r++) for(int k = 0; k < m->nrCols(); k++)
            {
                float v = m->data[r][k];
                if(IsMV(v)) continue;
                o->data[r][k] = (float)(fhseries::Fuzzy(v,sh,a,b,c,d,side));
            }
            ctx.Output(o,"membership","Fuzzy membership","FuzzyMembership");
            return true;
        });
    Add("MultiCriteria","Multi criteria analysis",cat,"Combines criteria maps into one suitability or risk map (as r.mcda.ahp): weights given, or from a matrix of pairwise comparisons (the analytic hierarchy process of Saaty: rows separated by ;, 1 equal, 3 moderate, 5 strong, 7 very strong, 9 extreme, 1/3 the other way); the report gives the weights and the consistency ratio (below 0.1 is consistent). The criteria are scaled from 0 to 1 first (minmax; invert for criteria where low is good), and combined as a weighted sum or a weighted product.",
        {"mcda","ahp","multi criteria","r.mcda","weighted overlay","suitability","risk","saaty"},
        {ParamText("maps","The criteria (names of maps, separated by commas)",""),ParamText("weights","Weights (one per map; empty: from the comparisons)",""),ParamText("comparisons","Pairwise comparisons (rows separated by ;) (optional)",""),
         ParamText("invert","Criteria where low values are good (names) (optional)",""),ParamChoice("scaling","Scale the criteria",{"minmax","none"},"minmax"),ParamChoice("aggregation","Combine as",{"weighted_sum","weighted_product"},"weighted_sum")},
        {ToolOutput("suitability","Map","The combined map")},
        [](ToolContext & ctx)
        {
            std::string err;
            std::string names = ctx.args.GetText("maps","");
            std::vector<const GeoMapf *> maps = MapsOfNames(names,err);
            if(!err.empty()) { ctx.error = err; return false; }
            if(maps.empty()) { ctx.error = "No criteria"; return false; }
            for(auto * m : maps) if(!SameGrid(m,maps[0])) { ctx.error = "The criteria need the same rows and columns"; return false; }
            size_t n = maps.size();
            std::vector<double> w = Numbers(ctx.args.GetText("weights",""));
            double cr = 0;
            std::ostringstream rep;
            if(w.empty())
            {
                std::string cmp = ctx.args.GetText("comparisons","");
                std::vector<std::vector<double>> mat;
                std::string row;
                for(char ch : cmp + ";") { if(ch == ';' || ch == '\n') { std::vector<double> r = Numbers(row); if(!r.empty()) mat.push_back(r); row.clear(); } else row += ch == ',' ? ' ' : ch; }
                if(mat.empty()) w.assign(n,1.0 / n);
                else
                {
                    if(mat.size() != n) { ctx.error = "The comparisons need one row per criterion"; return false; }
                    for(auto & r : mat) if(r.size() != n) { ctx.error = "The comparisons need one column per criterion"; return false; }
                    w = fhseries::Ahp(mat,cr);
                    rep << "consistency ratio " << cr << (cr < 0.1? " (consistent)" : " (not consistent: revise the comparisons)") << "\n";
                }
            }
            if(w.size() != n) { ctx.error = "Give one weight per criterion"; return false; }
            double sw = 0;
            for(double v : w) sw += v;
            for(double & v : w) v /= sw;
            std::vector<std::string> nm;
            {
                std::string cur;
                for(char ch : names + ",") { if(ch == ',' || ch == ';') { size_t a = cur.find_first_not_of(' '), b = cur.find_last_not_of(' '); if(a != std::string::npos) nm.push_back(cur.substr(a,b - a + 1)); cur.clear(); } else cur += ch; }
            }
            std::set<std::string> inv;
            {
                std::string cur;
                for(char ch : ctx.args.GetText("invert","") + ",") { if(ch == ',' || ch == ';') { size_t a = cur.find_first_not_of(' '), b = cur.find_last_not_of(' '); if(a != std::string::npos) inv.insert(cur.substr(a,b - a + 1)); cur.clear(); } else cur += ch; }
            }
            bool mm = ctx.args.GetText("scaling","minmax") == "minmax", prod = ctx.args.GetText("aggregation","weighted_sum") == "weighted_product";
            std::vector<double> lo(n,1e300), hi(n,-1e300);
            for(size_t k = 0; k < n; k++) for(int r = 0; r < maps[k]->nrRows(); r++) for(int c = 0; c < maps[k]->nrCols(); c++) { float v = maps[k]->data[r][c]; if(!IsMV(v)) { lo[k] = std::min(lo[k],(double)(v)); hi[k] = std::max(hi[k],(double)(v)); } }
            GeoMapf * out = NewMV(maps[0]);
            for(int r = 0; r < out->nrRows(); r++) for(int c = 0; c < out->nrCols(); c++)
            {
                double s = prod? 1.0 : 0.0;
                bool ok = true;
                for(size_t k = 0; k < n && ok; k++)
                {
                    float v = maps[k]->data[r][c];
                    if(IsMV(v)) { ok = false; break; }
                    double x = v;
                    if(mm) x = hi[k] > lo[k]? (x - lo[k]) / (hi[k] - lo[k]) : 1.0;
                    if(k < nm.size() && inv.count(nm[k])) x = mm? 1.0 - x : -x;
                    if(prod) s *= std::pow(std::max(0.0,x),w[k]); else s += w[k] * x;
                }
                if(ok) out->data[r][c] = (float)(s);
            }
            ctx.Output(out,"suitability","Multi criteria result","MultiCriteria");
            for(size_t k = 0; k < n; k++) rep << (k < nm.size()? nm[k] : std::to_string(k + 1)) << " weight " << w[k] << "\n";
            ctx.result_text = rep.str();
            return true;
        });
    Add("RandomPoints","Random points",cat,"Random points in the cells of a map that have a value (not 0 with nonzero; as r.random and v.random): over all cells, per class of the map in proportion to its area or the same number per class, at least a distance apart. For training and validation samples. The points get the value of the map and their class.",
        {"random","sample","r.random","v.random","stratified","training","validation"},
        {ParamData("map","The map (the cells with a value; classes for the strata)","Map"),ParamInteger("count","Number of points",100,1,100000000),ParamChoice("stratify","Strata",{"none","proportional","equal"},"none"),
         ParamNumber("min_distance","Distance between points at least (m)",0.0,0.0,1e8,"m"),ParamBool("nonzero","Leave out cells with 0",false),ParamInteger("seed","Random seed",1,0,1000000)},
        {ToolOutput("points","Shapes","The points")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"map","map");
            if(m == nullptr) return false;
            std::vector<fhseries::Sample> s = fhseries::Random(m,(int)(ctx.args.GetNumber("count",100)),ctx.args.GetText("stratify","none"),ctx.args.GetNumber("min_distance",0.0),ctx.args.GetBool("nonzero",false),(unsigned)(ctx.args.GetNumber("seed",1)));
            ShapeLayer * l = nullptr;
            ShapeFile * out = NewLayer(m->projectionstring(),{"value","stratum"},l);
            for(auto & p : s)
            {
                XY xy = CenterOf(m,p.r,p.c);
                int f = AddPoint(l,xy.first,xy.second);
                l->SetFeatureAttribute(f,"value",p.v);
                l->SetFeatureAttribute(f,"stratum",(double)(p.stratum));
            }
            ctx.Output(out,"points","Random points","RandomPoints");
            ctx.result_text = std::to_string(s.size()) + " points";
            return true;
        });
}
