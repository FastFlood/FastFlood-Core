#ifndef MHSTORM_H
#define MHSTORM_H

/**
 * EXPERIMENTAL (fhexp::multihazard): the weather of a storm over time, one timeline for the rain and the wind.
 *
 * As a text, a row per moment: minutes, rain (mm/h), wind (m/s), direction (degrees, where the wind comes from), the rows
 * on lines or with ; between them. The rain of a row falls until the next one; the wind goes gradually to the next row.
 * The storm ends at the last row:
 *
 *   0, 10, 12, 60
 *   60, 45, 28, 75
 *   180, 0, 15, 180
 */

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace fhexp
{
namespace multihazard
{

struct StormStep
{
    double minutes = 0.0, rain = 0.0, wind = 0.0, direction = 270.0;
};

struct Storm
{
    std::vector<StormStep> steps;      // in the order of the time

    double Minutes() const { return steps.empty()? 0.0 : steps.back().minutes; }
    // the rain of the whole storm (mm)
    double RainTotal() const
    {
        double mm = 0.0;
        for(size_t i = 0; i + 1 < steps.size(); i++) mm += steps[i].rain * (steps[i + 1].minutes - steps[i].minutes) / 60.0;
        return mm;
    }
    double WindMax() const
    {
        double w = 0.0;
        for(const StormStep & s : steps) w = std::max(w,s.wind);
        return w;
    }
    void Sort() { std::stable_sort(steps.begin(),steps.end(),[](const StormStep & a, const StormStep & b) { return a.minutes < b.minutes; }); }

    std::string Text() const
    {
        std::string out;
        for(const StormStep & s : steps)
        {
            char b[128];
            std::snprintf(b,sizeof(b),"%s%.6g,%.6g,%.6g,%.6g",out.empty()? "" : "; ",s.minutes,s.rain,s.wind,s.direction);
            out += b;
        }
        return out;
    }
    // reads the text; false with what is wrong in err
    static bool Parse(const std::string & text, Storm & out, std::string & err)
    {
        out.steps.clear();
        std::string rows = text, row;
        std::replace(rows.begin(),rows.end(),';','\n');
        std::istringstream in(rows);
        while(std::getline(in,row))
        {
            std::replace(row.begin(),row.end(),',',' ');
            std::istringstream values(row);
            std::vector<double> v;
            for(double x; values >> x;) v.push_back(x);
            if(v.empty() && row.find_first_not_of(" \t\r") == std::string::npos) continue;
            if(!values.eof() || v.size() != 4) { err = "A row of the storm needs four numbers: minutes, rain, wind, direction. Not: " + row; return false; }
            if(v[0] < 0.0 || v[1] < 0.0 || v[2] < 0.0) { err = "The time, rain and wind of a storm are not negative: " + row; return false; }
            out.steps.push_back({v[0],v[1],v[2],std::fmod(std::fmod(v[3],360.0) + 360.0,360.0)});
        }
        out.Sort();
        if(out.steps.size() < 2 || out.Minutes() <= 0.0) { err = "A storm needs two rows at least, from the start to the end"; return false; }
        return true;
    }

    // the storms to begin with. Hurricane: the wind drops in the eye and comes back from the other side
    static Storm Shower() { return {{{0,5,6,240},{10,60,14,250},{25,90,18,260},{40,30,12,270},{60,0,8,280}}}; }
    static Storm WinterStorm() { return {{{0,4,12,220},{60,8,20,235},{120,12,27,250},{180,8,24,270},{240,3,16,290},{300,0,12,300}}}; }
    static Storm Hurricane() { return {{{0,10,20,40},{60,30,33,45},{120,60,50,50},{165,5,8,50},{195,5,8,230},{240,70,48,230},{300,35,32,225},{360,0,18,220}}}; }
};

}
}

#endif
