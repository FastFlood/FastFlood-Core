#ifndef FHSCRIPTCHARTS_H
#define FHSCRIPTCHARTS_H

/*
 * Charts made by scripts (ChartShow), shown in the Charts panel of the shell (ui/fhchartspanel.h)
 */

#include <string>
#include <vector>
#include <mutex>
#include <map>
#include "fhchartdata.h"

struct FHScriptCharts
{
    std::mutex mutex;
    std::vector<FHChart> charts;

    // adds a chart, or replaces the chart with the same title
    void Set(const FHChart & c)
    {
        std::lock_guard<std::mutex> lock(mutex);
        for(FHChart & e : charts)
        {
            if(e.title == c.title)
            {
                e = c;
                return;
            }
        }
        charts.push_back(c);
    }

    void Remove(const std::string & title)
    {
        std::lock_guard<std::mutex> lock(mutex);
        for(size_t i = 0; i < charts.size(); i++)
        {
            if(charts[i].title == title)
            {
                charts.erase(charts.begin() + (long)(i));
                return;
            }
        }
    }

    void Clear()
    {
        std::lock_guard<std::mutex> lock(mutex);
        charts.clear();
    }

    std::vector<FHChart> Copy()
    {
        std::lock_guard<std::mutex> lock(mutex);
        return charts;
    }
};

// where the charts were drawn last (window pixels, from the Charts panel): for ChartSave, which saves that part of the
// window as an image
struct FHChartRect
{
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};
struct FHScriptChartRects
{
    std::mutex mutex;
    std::map<std::string,FHChartRect> rects;
    void Set(const std::string & title, const FHChartRect & r) { std::lock_guard<std::mutex> l(mutex); rects[title] = r; }
    bool Get(const std::string & title, FHChartRect & r) { std::lock_guard<std::mutex> l(mutex); auto it = rects.find(title); if(it == rects.end()) return false; r = it->second; return true; }
};
inline FHScriptChartRects & GetScriptChartRects()
{
    static FHScriptChartRects r;
    return r;
}

inline FHScriptCharts & GetScriptCharts()
{
    static FHScriptCharts c;
    return c;
}

#endif // FHSCRIPTCHARTS_H
