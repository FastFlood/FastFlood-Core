#ifndef FHCHARTDATA_H
#define FHCHARTDATA_H

/*
 * The data of a chart (no drawing: ui/fhchart.h draws it with ImPlot)
 *  - series as lines, bars, points or areas, with an optional uncertainty band (lo and hi) and on a second y axis,
 *  - tick labels for categories (months, directions), log axes, horizontal reference lines,
 *  - as a table and as comma separated values (copy, save).
 * The climate panels, the time series of the simulation and the scripts make charts with it.
 */

#include <string>
#include <algorithm>
#include <vector>
#include <set>
#include <sstream>
#include <cmath>
#include <cstdint>
#include <cstdlib>

enum class FHChartKind
{
    Line = 0,
    Bars,
    Points,
    Area
};

struct FHChartSeries
{
    std::string name;
    std::vector<double> x, y, lo, hi;      // lo and hi: uncertainty band (empty: none)
    FHChartKind kind = FHChartKind::Line;
    bool y2 = false;                       // on the second (right) y axis
    uint32_t color = 0;                    // 0xRRGGBBAA, 0: the colors of the chart
    std::string unit;
};

struct FHChartLine
{
    double y = 0.0;
    std::string label;
    bool y2 = false;
};

struct FHChart
{
    std::string title;
    std::string xlabel;
    std::string ylabel;
    std::string y2label;
    bool logx = false;
    bool logy = false;
    bool bars = false;                     // every series as bars (older charts)
    std::vector<std::string> ticks;        // labels at the x values of the first series (categories)
    std::vector<FHChartSeries> series;
    std::vector<FHChartLine> lines;        // horizontal reference lines (thresholds, the mean)
    std::string note;                      // source or remark, shown under the chart

    FHChartSeries & Add(const std::string & name, const std::vector<double> & x, const std::vector<double> & y, FHChartKind kind = FHChartKind::Line)
    {
        FHChartSeries s;
        s.name = name;
        s.x = x;
        s.y = y;
        s.kind = kind;
        series.push_back(s);
        return series.back();
    }

    // the label of an x value (the tick of a category, or the number)
    std::string XText(double x) const
    {
        if(!ticks.empty() && !series.empty())
        {
            const std::vector<double> & xs = series[0].x;
            for(size_t i = 0; i < xs.size() && i < ticks.size(); i++)
            {
                if(std::fabs(xs[i] - x) < 1e-9)
                {
                    return ticks[i];
                }
            }
        }
        std::ostringstream o;
        o << x;
        return o.str();
    }

    // all x values of the series (sorted, once)
    std::vector<double> AllX() const
    {
        std::set<double> xs;
        for(const FHChartSeries & s : series)
        {
            xs.insert(s.x.begin(),s.x.end());
        }
        return std::vector<double>(xs.begin(),xs.end());
    }

    // comma separated values: a column with x and one for every series (and its band)
    std::string Csv(char sep = ',') const
    {
        std::ostringstream o;
        auto quote = [&](const std::string & t)
        {
            if(t.find(sep) == std::string::npos && t.find('"') == std::string::npos)
            {
                return t;
            }
            std::string q = "\"";
            for(char ch : t)
            {
                q += ch == '"'? std::string("\"\"") : std::string(1,ch);
            }
            return q + "\"";
        };
        o << quote(xlabel.empty()? std::string("x") : xlabel);
        for(const FHChartSeries & s : series)
        {
            std::string n = s.name.empty()? std::string("y") : s.name;
            o << sep << quote(n);
            if(s.lo.size() == s.x.size() && s.hi.size() == s.x.size())
            {
                o << sep << quote(n + " low") << sep << quote(n + " high");
            }
        }
        o << "\n";
        o.precision(10);
        for(double x : AllX())
        {
            o << quote(XText(x));
            for(const FHChartSeries & s : series)
            {
                bool band = s.lo.size() == s.x.size() && s.hi.size() == s.x.size();
                size_t k = 0;
                while(k < s.x.size() && std::fabs(s.x[k] - x) > 1e-12) k++;
                bool has = k < s.x.size() && k < s.y.size();
                o << sep;
                if(has) o << s.y[k];
                if(band)
                {
                    o << sep;
                    if(has) o << s.lo[k];
                    o << sep;
                    if(has) o << s.hi[k];
                }
            }
            o << "\n";
        }
        return o.str();
    }
};

// a chart of comma separated values: a header line, the first column x (numbers, or labels that become categories),
// every other column a series. options (separated by ;): bars, points, area (the kind of all series), logx, logy,
// xlabel=.., ylabel=.., y2label=.., y2=name,name (series on the right axis), bars=name,name (some series as bars),
// line=value:label (a reference line), note=..
inline bool FHChartFromCsv(const std::string & title, const std::string & csv, const std::string & options, FHChart & ch, std::string & err)
{
    auto trim = [](std::string t)
    {
        while(!t.empty() && (t.back() == '\r' || t.back() == ' ' || t.back() == '\t')) t.pop_back();
        size_t i = 0;
        while(i < t.size() && (t[i] == ' ' || t[i] == '\t')) i++;
        return t.substr(i);
    };
    auto split = [&](const std::string & line, char sep)
    {
        std::vector<std::string> out;
        std::string cur;
        bool q = false;
        for(size_t i = 0; i < line.size(); i++)
        {
            char c = line[i];
            if(c == '"')
            {
                if(q && i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; i++; }
                else q = !q;
            }else if(c == sep && !q)
            {
                out.push_back(trim(cur));
                cur.clear();
            }else
            {
                cur += c;
            }
        }
        out.push_back(trim(cur));
        return out;
    };
    std::vector<std::string> lines;
    {
        std::istringstream in(csv);
        std::string l;
        while(std::getline(in,l))
        {
            if(!trim(l).empty()) lines.push_back(l);
        }
    }
    if(lines.size() < 2)
    {
        err = "The chart needs a header line and at least one line of values";
        return false;
    }
    char sep = lines[0].find('\t') != std::string::npos? '\t' : (lines[0].find(';') != std::string::npos && lines[0].find(',') == std::string::npos? ';' : ',');
    std::vector<std::string> head = split(lines[0],sep);
    if(head.size() < 2)
    {
        err = "The chart needs a column for x and at least one column of values";
        return false;
    }
    ch = FHChart();
    ch.title = title;
    ch.xlabel = head[0];
    std::vector<std::vector<double>> cols(head.size());
    std::vector<std::string> labels;
    bool numeric_x = true;
    for(size_t r = 1; r < lines.size(); r++)
    {
        std::vector<std::string> v = split(lines[r],sep);
        v.resize(head.size());
        labels.push_back(v[0]);
        for(size_t c = 0; c < head.size(); c++)
        {
            char * end = nullptr;
            double d = std::strtod(v[c].c_str(),&end);
            bool ok = !v[c].empty() && end != nullptr && *end == '\0';
            if(c == 0 && !ok) numeric_x = false;
            cols[c].push_back(ok? d : std::nan(""));
        }
    }
    std::vector<double> x;
    for(size_t r = 0; r < labels.size(); r++)
    {
        x.push_back(numeric_x? cols[0][r] : (double)(r + 1));
    }
    if(!numeric_x)
    {
        ch.ticks = labels;
    }
    //options
    FHChartKind kind = FHChartKind::Line;
    std::set<std::string> y2, bars;
    std::istringstream os(options);
    std::string o;
    while(std::getline(os,o,';'))
    {
        o = trim(o);
        std::string k = o, val;
        size_t eq = o.find('=');
        if(eq != std::string::npos)
        {
            k = trim(o.substr(0,eq));
            val = trim(o.substr(eq + 1));
        }
        auto names = [&](std::set<std::string> & to){ std::istringstream ns(val); std::string n; while(std::getline(ns,n,',')) to.insert(trim(n)); };
        if(k == "bars" && val.empty()) kind = FHChartKind::Bars;
        else if(k == "bars") names(bars);
        else if(k == "points") kind = FHChartKind::Points;
        else if(k == "area") kind = FHChartKind::Area;
        else if(k == "logx") ch.logx = true;
        else if(k == "logy") ch.logy = true;
        else if(k == "xlabel") ch.xlabel = val;
        else if(k == "ylabel") ch.ylabel = val;
        else if(k == "y2label") ch.y2label = val;
        else if(k == "y2") names(y2);
        else if(k == "note") ch.note = val;
        else if(k == "line")
        {
            FHChartLine ln;
            size_t c = val.find(':');
            ln.y = std::atof(val.substr(0,c).c_str());
            if(c != std::string::npos) ln.label = val.substr(c + 1);
            ch.lines.push_back(ln);
        }
    }
    for(size_t c = 1; c < head.size(); c++)
    {
        //the values that are numbers
        std::vector<double> sx, sy;
        for(size_t r = 0; r < x.size(); r++)
        {
            if(std::isfinite(cols[c][r]) && std::isfinite(x[r]))
            {
                sx.push_back(x[r]);
                sy.push_back(cols[c][r]);
            }
        }
        FHChartSeries & s = ch.Add(head[c],sx,sy,bars.count(head[c]) > 0? FHChartKind::Bars : kind);
        s.y2 = y2.count(head[c]) > 0;
    }
    return true;
}

// a histogram of values (bars of the counts in bins of equal width; the number of values, the mean, the median and the
// bin width in the note); false when there are no values
inline bool FHChartHistogram(std::vector<double> v, const std::string & title, int bins, const std::string & xlabel, FHChart & ch)
{
    if(v.empty())
    {
        return false;
    }
    bins = bins < 1? 1 : (bins > 1000? 1000 : bins);
    double lo = *std::min_element(v.begin(),v.end()), hi = *std::max_element(v.begin(),v.end());
    if(!(hi > lo)) hi = lo + 1.0;
    double w = (hi - lo)/(double)(bins);
    std::vector<double> x((size_t)(bins)), n((size_t)(bins),0.0);
    for(int i = 0; i < bins; i++) x[(size_t)(i)] = lo + w * (i + 0.5);
    double sum = 0.0;
    for(double d : v)
    {
        n[(size_t)(std::min(bins - 1,(int)((d - lo)/w)))] += 1.0;
        sum += d;
    }
    size_t mid = v.size()/2;
    std::nth_element(v.begin(),v.begin() + (long)(mid),v.end());
    ch = FHChart();
    ch.title = title.empty()? "Histogram" : title;
    ch.xlabel = xlabel.empty()? "Value" : xlabel;
    ch.ylabel = "Count";
    ch.Add("Count",x,n,FHChartKind::Bars);
    std::ostringstream o;
    o.precision(5);
    o << v.size() << " values, mean " << sum/(double)(v.size()) << ", median " << v[mid] << ", bin width " << w;
    ch.note = o.str();
    return true;
}

// points of y against x with the straight line through them (at most 20000 points are drawn); false when x and y do not
// have the same number of values, or fewer than two
inline bool FHChartScatter(const std::vector<double> & x, const std::vector<double> & y, const std::string & title, const std::string & xlabel, const std::string & ylabel, FHChart & ch)
{
    if(x.size() < 2 || x.size() != y.size())
    {
        return false;
    }
    std::vector<double> px, py;
    size_t step = std::max<size_t>(1,x.size()/20000);
    for(size_t i = 0; i < x.size(); i += step)
    {
        px.push_back(x[i]);
        py.push_back(y[i]);
    }
    double mx = 0.0, my = 0.0;
    for(size_t i = 0; i < x.size(); i++) { mx += x[i]; my += y[i]; }
    mx /= (double)(x.size());
    my /= (double)(x.size());
    double sxy = 0.0, sxx = 0.0, syy = 0.0;
    for(size_t i = 0; i < x.size(); i++)
    {
        sxy += (x[i] - mx) * (y[i] - my);
        sxx += (x[i] - mx) * (x[i] - mx);
        syy += (y[i] - my) * (y[i] - my);
    }
    ch = FHChart();
    ch.title = title.empty()? "Scatter" : title;
    ch.xlabel = xlabel.empty()? "x" : xlabel;
    ch.ylabel = ylabel.empty()? "y" : ylabel;
    ch.Add("Values",px,py,FHChartKind::Points);
    if(sxx > 0.0)
    {
        double b = sxy/sxx, a = my - b * mx;
        double lo = *std::min_element(x.begin(),x.end()), hi = *std::max_element(x.begin(),x.end());
        ch.Add("Fit",{lo,hi},{a + b * lo,a + b * hi},FHChartKind::Line);
        std::ostringstream o;
        o.precision(5);
        o << x.size() << " values, y = " << a << " + " << b << " x, r = " << (syy > 0.0? sxy/std::sqrt(sxx * syy) : 0.0);
        if(step > 1) o << " (every " << step << "th value drawn)";
        ch.note = o.str();
    }
    return true;
}

#endif // FHCHARTDATA_H
