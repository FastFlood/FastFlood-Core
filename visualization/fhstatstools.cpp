// The registration of the tools of fhstatstools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhstatstools.h"

void FHRegisterStatisticsTools()
{
    auto add = [](ToolInfo t, std::function<bool(ToolContext &)> run)
    {
        if(GetToolRegistry().Find(t.id) != nullptr) return;
        t.origin = "C++";
        t.run = [run](ToolContext & ctx) -> bool
        {
            try
            {
                return run(ctx);
            }catch(const std::exception & e)
            {
                ctx.error = e.what();
            }catch(...)
            {
                ctx.error = "The statistics failed";
            }
            return false;
        };
        GetToolRegistry().Register(t);
    };

    {
        ToolInfo t;
        t.id = "Statistics";
        t.name = "Statistics and histogram";
        t.category = "Statistics";
        t.description = "The statistics of the cells of a map, or of a number attribute of shapes: count, missing values, minimum, maximum, mean, median, standard deviation, skewness, kurtosis, sum, percentiles and a histogram (in the log of the run).";
        t.keywords = {"statistics","stats","histogram","min","max","mean","median","percentile","quantile","standard deviation","describe","summary"};
        t.params.push_back(ParamData("map","A map (or leave empty and give shapes)","Map",true));
        t.params.push_back(ParamData("shapes","Shapes with a number attribute","Shapes",true));
        ToolParam at = ParamText("attribute","The attribute of the shapes (for shapes)","value");
        t.params.push_back(at);
        t.params.push_back(ParamInteger("bins","Classes of the histogram",20,2,200));
        add(t,[](ToolContext & ctx) -> bool
        {
            GeoMapf * m = ctx.args.GetData<GeoMapf>("map");
            ShapeFile * sf = ctx.args.GetData<ShapeFile>("shapes");
            std::vector<double> v;
            size_t missing = 0;
            std::string what;
            if(m != nullptr)
            {
                v = fhstats::MapValues(m,missing);
                what = "the map (" + std::to_string(m->nrCols()) + " x " + std::to_string(m->nrRows()) + " cells)";
            }else if(sf != nullptr)
            {
                std::string a = ctx.args.GetText("attribute","value");
                if(!fhstats::AttributeValues(sf,a,v,missing,ctx.error)) return false;
                what = "the attribute " + a;
            }else
            {
                ctx.error = "No data: give a map or shapes";
                return false;
            }
            fhstats::Summary s = fhstats::Summarize(std::move(v),missing);
            int bins = (int)(ctx.args.GetNumber("bins",20));
            fhstats::LogSummary(ctx,s,what,bins);
            //the histogram in the Charts panel, with the main numbers
            if(s.n > 0 && s.mx > s.mn)
            {
                std::vector<size_t> h((size_t)(bins),0);
                for(double x : s.sorted) h[(size_t)(std::clamp((int)((x - s.mn)/(s.mx - s.mn) * bins),0,bins - 1))]++;
                std::string csv = "value,count\n";
                for(int b = 0; b < bins; b++) csv += fhstats::Num(s.mn + (s.mx - s.mn) * (b + 0.5)/bins) + "," + std::to_string(h[(size_t)(b)]) + "\n";
                std::string note = "n " + std::to_string(s.n) + ", min " + fhstats::Num(s.mn) + ", max " + fhstats::Num(s.mx) + ", mean " + fhstats::Num(s.mean) + ", median " + fhstats::Num(s.Q(50)) + ", sd " + fhstats::Num(s.sd) + ", p5 " + fhstats::Num(s.Q(5)) + ", p95 " + fhstats::Num(s.Q(95));
                fhstats::ShowChart("Histogram of " + what,csv,"bars;xlabel=value;ylabel=count;note=" + note);
            }
            return true;
        });
    }

    {
        ToolInfo t;
        t.id = "Correlation";
        t.name = "Correlation and errors";
        t.category = "Statistics";
        t.description = "Two maps on the same grid (for example a model and observations), or two number attributes of shapes, compared cell by cell: Pearson and Spearman correlation, R2, the linear regression (b = slope a + intercept), RMSE, MAE, bias and the Nash-Sutcliffe efficiency (a: observed, b: modelled). The difference b - a as a map.";
        t.keywords = {"correlation","pearson","spearman","regression","r2","rmse","mae","bias","nse","nash","compare","validation","error","difference"};
        t.params.push_back(ParamData("a","The first map (observed)","Map",true));
        t.params.push_back(ParamData("b","The second map (modelled), on the same grid","Map",true));
        t.params.push_back(ParamData("shapes","Or shapes with two number attributes","Shapes",true));
        ToolParam pa = ParamText("attribute_a","The first attribute (observed), for shapes (optional)","");
        pa.optional = true;
        t.params.push_back(pa);
        ToolParam pb = ParamText("attribute_b","The second attribute (modelled), for shapes (optional)","");
        pb.optional = true;
        t.params.push_back(pb);
        t.outputs.push_back(ToolOutput("difference","Map","b - a (maps only)"));
        add(t,[](ToolContext & ctx) -> bool
        {
            GeoMapf * a = ctx.args.GetData<GeoMapf>("a");
            GeoMapf * b = ctx.args.GetData<GeoMapf>("b");
            ShapeFile * sf = ctx.args.GetData<ShapeFile>("shapes");
            std::vector<double> va, vb;
            if(a != nullptr && b != nullptr)
            {
                if(a->nrRows() != b->nrRows() || a->nrCols() != b->nrCols())
                {
                    ctx.error = "The maps are not on the same grid (resample one first)";
                    return false;
                }
                GeoMapf * d = a->GetCopy();
                for(int r = 0; r < a->nrRows(); r++)
                    for(int c = 0; c < a->nrCols(); c++)
                    {
                        float x = a->data[r][c], y = b->data[r][c];
                        if(pcr::isMV(x) || pcr::isMV(y) || !std::isfinite(x) || !std::isfinite(y)) { pcr::setMV(d->data[r][c]); continue; }
                        va.push_back(x); vb.push_back(y);
                        d->data[r][c] = y - x;
                    }
                ctx.Output(d,"difference","Difference (b - a)","Correlation");
            }else if(sf != nullptr)
            {
                std::string aa = ctx.args.GetText("attribute_a",""), ab = ctx.args.GetText("attribute_b","");
                for(int li = 0; li < sf->GetLayerCount(); li++)
                {
                    ShapeLayer * l = sf->GetLayer(li);
                    if(l == nullptr) continue;
                    int ia = l->GetAttributeIndex(aa), ib = l->GetAttributeIndex(ab);
                    if(ia < 0 || ib < 0) continue;
                    for(int fi = 0; fi < l->GetFeatureCount(); fi++)
                    {
                        double x = std::strtod(l->GetAttributeValue(ia,fi).c_str(),nullptr), y = std::strtod(l->GetAttributeValue(ib,fi).c_str(),nullptr);
                        if(std::isfinite(x) && std::isfinite(y)) { va.push_back(x); vb.push_back(y); }
                    }
                }
            }else
            {
                ctx.error = "Give two maps, or shapes with two attributes";
                return false;
            }
            size_t n = va.size();
            if(n < 3)
            {
                ctx.error = "Fewer than 3 pairs of values";
                return false;
            }
            double r = fhstats::Pearson(va,vb);
            double rs = fhstats::Pearson(fhstats::Ranks(va),fhstats::Ranks(vb));
            double ma = 0, mb = 0;
            for(size_t i = 0; i < n; i++) { ma += va[i]; mb += vb[i]; }
            ma /= (double)(n); mb /= (double)(n);
            double sab = 0, saa = 0, se = 0, ae = 0, ss = 0;
            for(size_t i = 0; i < n; i++)
            {
                sab += (va[i] - ma) * (vb[i] - mb);
                saa += (va[i] - ma) * (va[i] - ma);
                double e = vb[i] - va[i];
                se += e * e;
                ae += std::fabs(e);
            }
            ss = saa;
            double slope = saa > 0? sab/saa : NAN, icpt = mb - slope * ma;
            using fhstats::Num;
            ctx.Log("Pairs: " + std::to_string(n));
            ctx.Log("Pearson r " + Num(r) + ", R2 " + Num(r * r) + ", Spearman rho " + Num(rs));
            ctx.Log("Regression: b = " + Num(slope) + " a + " + Num(icpt));
            ctx.Log("RMSE " + Num(std::sqrt(se/(double)(n))) + ", MAE " + Num(ae/(double)(n)) + ", bias (mean b - a) " + Num(mb - ma) + ", relative bias " + Num(ma != 0.0? (mb - ma)/std::fabs(ma) : NAN));
            ctx.Log("Nash-Sutcliffe efficiency " + Num(ss > 0? 1.0 - se/ss : NAN));
            //the pairs as points (a sample of at most 3000) in the Charts panel
            {
                std::string csv = "a,b\n";
                size_t step = std::max<size_t>(1,n/3000);
                for(size_t i = 0; i < n; i += step) csv += Num(va[i]) + "," + Num(vb[i]) + "\n";
                fhstats::ShowChart("Correlation",csv,"points;xlabel=a;ylabel=b;note=r " + Num(r) + ", R2 " + Num(r * r) + ", rho " + Num(rs) + ", fit b ~ " + Num(slope) + " a + " + Num(icpt) + ", RMSE " + Num(std::sqrt(se/(double)(n))) + ", NSE " + Num(ss > 0? 1.0 - se/ss : NAN));
            }
            return true;
        });
    }

    {
        ToolInfo t;
        t.id = "ZonalStatistics";
        t.name = "Zonal statistics";
        t.category = "Statistics";
        t.description = "The statistics of a map per zone: zones from a map of zone numbers, or from polygons (each polygon a zone). Per zone in the log (count, min, max, mean, sum, standard deviation, median), and a map with the chosen statistic of the zone in every cell of it.";
        t.keywords = {"zonal","zones","statistics","per polygon","aggregate","catchment","mean per zone","sum per zone"};
        t.params.push_back(ParamData("map","The values","Map"));
        t.params.push_back(ParamData("zones","A map of zone numbers","Map",true));
        t.params.push_back(ParamData("polygons","Or polygons (each one a zone)","Shapes",true));
        t.params.push_back(ParamChoice("statistic","The statistic in the output map",{"mean","sum","min","max","median","sd","count"},"mean"));
        t.outputs.push_back(ToolOutput("zonal","Map","The statistic of the zone of every cell"));
        add(t,[](ToolContext & ctx) -> bool
        {
            GeoMapf * m = ctx.args.GetData<GeoMapf>("map");
            GeoMapf * z = ctx.args.GetData<GeoMapf>("zones");
            ShapeFile * sf = ctx.args.GetData<ShapeFile>("polygons");
            if(m == nullptr)
            {
                ctx.error = "No map";
                return false;
            }
            std::unique_ptr<GeoMapf> zown;
            if(z == nullptr && sf != nullptr)
            {
                //(the polygons numbered 1, 2, ... and rasterized onto the grid of the map)
                ShapeFile * cp = sf->GetCopy();
                int k = 0;
                for(int li = 0; li < cp->GetLayerCount(); li++)
                {
                    ShapeLayer * l = cp->GetLayer(li);
                    int a = l->AddAttribute("fh_zone",ATTRIBUTE_TYPE_FLOAT64);
                    for(int fi = 0; fi < l->GetFeatureCount(); fi++) l->SetFeatureAttribute(fi,a,(double)(++k));
                }
                zown.reset(m->GetCopy0());
                for(int r = 0; r < zown->nrRows(); r++) for(int c = 0; c < zown->nrCols(); c++) pcr::setMV(zown->data[r][c]);
                Rasterize(zown.get(),cp,"fh_zone",false);
                cp->Destroy();
                delete cp;
                z = zown.get();
            }
            if(z == nullptr)
            {
                ctx.error = "No zones: give a map of zone numbers or polygons";
                return false;
            }
            if(z->nrRows() != m->nrRows() || z->nrCols() != m->nrCols())
            {
                ctx.error = "The zones are not on the grid of the map (resample them first)";
                return false;
            }
            std::map<long long,std::vector<double>> zv;
            for(int r = 0; r < m->nrRows(); r++)
                for(int c = 0; c < m->nrCols(); c++)
                {
                    float zz = z->data[r][c], x = m->data[r][c];
                    if(pcr::isMV(zz) || !std::isfinite(zz) || pcr::isMV(x) || !std::isfinite(x)) continue;
                    zv[std::llround(zz)].push_back(x);
                }
            std::string st = ctx.args.GetText("statistic","mean");
            std::map<long long,double> zs;
            ctx.Log("zone   count   min   max   mean   sum   sd   median");
            int shown = 0;
            for(auto & kv : zv)
            {
                fhstats::Summary s = fhstats::Summarize(kv.second);
                double v = fhstats::Statistic(s,st);
                zs[kv.first] = v;
                if(shown++ < 500)
                {
                    using fhstats::Num;
                    ctx.Log(std::to_string(kv.first) + "   " + std::to_string(s.n) + "   " + Num(s.mn) + "   " + Num(s.mx) + "   " + Num(s.mean) + "   " + Num(s.sum) + "   " + Num(s.sd) + "   " + Num(s.Q(50)));
                }
            }
            if(zv.size() > 500) ctx.Log("(" + std::to_string(zv.size() - 500) + " more zones in the map)");
            if(!zs.empty() && zs.size() <= 300)
            {
                std::string csv = "zone," + st + "\n";
                for(auto & kv : zs) csv += std::to_string(kv.first) + "," + fhstats::Num(kv.second) + "\n";
                fhstats::ShowChart("Zonal " + st,csv,"bars;xlabel=zone;ylabel=" + st);
            }
            GeoMapf * out = m->GetCopy0();
            for(int r = 0; r < m->nrRows(); r++)
                for(int c = 0; c < m->nrCols(); c++)
                {
                    float zz = z->data[r][c];
                    auto it = (pcr::isMV(zz) || !std::isfinite(zz))? zs.end() : zs.find(std::llround(zz));
                    if(it == zs.end()) pcr::setMV(out->data[r][c]);
                    else out->data[r][c] = (float)(it->second);
                }
            ctx.Output(out,"zonal","Zonal " + st,"ZonalStatistics");
            return true;
        });
    }

    {
        ToolInfo t;
        t.id = "Standardize";
        t.name = "Standardize or rescale";
        t.category = "Statistics";
        t.description = "A map rescaled: z-score ((x - mean)/standard deviation), 0 to 1 between the minimum and maximum, or 0 to 1 between two percentiles (values outside clipped), or as percentile ranks (0 to 100).";
        t.keywords = {"standardize","normalize","rescale","z-score","zscore","min max","percentile rank","scale"};
        t.params.push_back(ParamData("map","The map","Map"));
        t.params.push_back(ParamChoice("method","How",{"z-score","min-max","percentiles","percentile rank"},"z-score"));
        t.params.push_back(ParamNumber("low","Percentiles: the low percentile",2.0,0.0,100.0));
        t.params.push_back(ParamNumber("high","Percentiles: the high percentile",98.0,0.0,100.0));
        t.outputs.push_back(ToolOutput("scaled","Map","The rescaled map"));
        add(t,[](ToolContext & ctx) -> bool
        {
            GeoMapf * m = ctx.args.GetData<GeoMapf>("map");
            if(m == nullptr)
            {
                ctx.error = "No map";
                return false;
            }
            size_t missing = 0;
            fhstats::Summary s = fhstats::Summarize(fhstats::MapValues(m,missing));
            if(s.n == 0)
            {
                ctx.error = "The map has no values";
                return false;
            }
            std::string me = ctx.args.GetText("method","z-score");
            double lo = s.Q(ctx.args.GetNumber("low",2.0)), hi = s.Q(ctx.args.GetNumber("high",98.0));
            GeoMapf * out = m->GetCopy();
            for(int r = 0; r < m->nrRows(); r++)
                for(int c = 0; c < m->nrCols(); c++)
                {
                    float & x = out->data[r][c];
                    if(pcr::isMV(x) || !std::isfinite(x)) continue;
                    double y;
                    if(me == "min-max") y = s.mx > s.mn? (x - s.mn)/(s.mx - s.mn) : 0.0;
                    else if(me == "percentiles") y = hi > lo? std::clamp((x - lo)/(hi - lo),0.0,1.0) : 0.0;
                    else if(me == "percentile rank") y = 100.0 * (double)(std::lower_bound(s.sorted.begin(),s.sorted.end(),(double)(x)) - s.sorted.begin())/(double)(std::max<size_t>(1,s.n - 1));
                    else y = s.sd > 0? (x - s.mean)/s.sd : 0.0;
                    x = (float)(y);
                }
            ctx.Output(out,"scaled","Rescaled (" + me + ")","Standardize");
            return true;
        });
    }
}
