#ifndef FHALG_ANIMATION_H
#define FHALG_ANIMATION_H

/*
 * A small framework for animations of maps, independent of the program (no maps, no files):
 *  - Ease:      easing curves from 0 to 1 (linear, in, out, in_out, smooth, step, sine, back, elastic, bounce)
 *  - Track:     a value over time from keyframes (time, value, easing towards the next key); angles take the shortest
 *               way round (350 to 10 degrees passes 0)
 *  - Timeline:  the frames between a start and an end (times, uniform or with an easing of the time itself), with
 *               named tracks: everything a frame needs to know about its moment
 *  - History:   the index of an animation as the program plays it back (history.json of the simulation history:
 *               the names of the layers, the time of every frame and the file of every layer of every frame)
 * The program adds the maps (visualization/fhanimation.h: GeoTIFF frames, the Animation object of scripts, frames
 * rendered in parallel by a script function, and the animated tools such as AnimatedShading).
 */

#include <vector>
#include <map>
#include <string>
#include <cmath>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <cstdio>
#include <cctype>

namespace fhalg
{

inline const std::vector<std::string> & EasingNames()
{
    static const std::vector<std::string> n = {"linear","in","out","in_out","smooth","step","sine","back","elastic","bounce"};
    return n;
}

inline bool IsEasing(const std::string & n) { const auto & v = EasingNames(); return std::find(v.begin(),v.end(),n) != v.end(); }

// an easing curve: 0 at x = 0, 1 at x = 1
inline double Ease(const std::string & name, double x)
{
    const double PI = 3.14159265358979;
    x = std::clamp(x,0.0,1.0);
    if(name == "in") return x * x * x;
    if(name == "out") { double y = 1.0 - x; return 1.0 - y * y * y; }
    if(name == "in_out") return x < 0.5? 4.0 * x * x * x : 1.0 - std::pow(-2.0 * x + 2.0,3.0) / 2.0;
    if(name == "smooth") return x * x * (3.0 - 2.0 * x);
    if(name == "step") return x < 1.0? 0.0 : 1.0;
    if(name == "sine") return 0.5 - 0.5 * std::cos(PI * x);
    if(name == "back") { const double c = 1.70158; return 1.0 + (c + 1.0) * std::pow(x - 1.0,3.0) + c * std::pow(x - 1.0,2.0); }
    if(name == "elastic") return x <= 0.0? 0.0 : (x >= 1.0? 1.0 : std::pow(2.0,-10.0 * x) * std::sin((x * 10.0 - 0.75) * 2.0 * PI / 3.0) + 1.0);
    if(name == "bounce")
    {
        const double n = 7.5625, d = 2.75;
        if(x < 1.0 / d) return n * x * x;
        if(x < 2.0 / d) { x -= 1.5 / d; return n * x * x + 0.75; }
        if(x < 2.5 / d) { x -= 2.25 / d; return n * x * x + 0.9375; }
        x -= 2.625 / d;
        return n * x * x + 0.984375;
    }
    return x;
}

struct AnimKey { double t = 0.0, v = 0.0; std::string ease = "linear"; };

struct Track
{
    std::vector<AnimKey> keys;           // sorted by time
    bool angle = false;                  // degrees: the shortest way round

    void Key(double t, double v, const std::string & ease = "linear")
    {
        for(AnimKey & k : keys) if(k.t == t) { k.v = v; k.ease = ease; return; }
        keys.push_back({t,v,ease});
        std::sort(keys.begin(),keys.end(),[](const AnimKey & a, const AnimKey & b) { return a.t < b.t; });
    }

    // the value at a time: the first or last key outside them, else eased from a key to the next (its easing)
    double At(double t) const
    {
        if(keys.empty()) return NAN;
        if(t <= keys.front().t) return keys.front().v;
        if(t >= keys.back().t) return keys.back().v;
        size_t i = 0;
        while(i + 1 < keys.size() && keys[i + 1].t < t) i++;
        const AnimKey & a = keys[i], & b = keys[i + 1];
        double f = Ease(a.ease,(t - a.t) / (b.t - a.t));
        double d = b.v - a.v;
        if(angle) { d = std::fmod(d,360.0); if(d > 180.0) d -= 360.0; if(d < -180.0) d += 360.0; }
        double v = a.v + f * d;
        if(angle) { v = std::fmod(v,360.0); if(v < 0) v += 360.0; }
        return v;
    }
};

struct Timeline
{
    double start = 0.0, end = 1.0;
    int frames = 25;
    std::string time_ease = "linear";    // the spacing of the frames over the time
    std::map<std::string,Track> tracks;

    double Time(int i) const
    {
        if(frames <= 1) return start;
        double x = (double)(std::clamp(i,0,frames - 1)) / (frames - 1);
        return start + Ease(time_ease,x) * (end - start);
    }
    std::vector<double> Times() const { std::vector<double> t; for(int i = 0; i < frames; i++) t.push_back(Time(i)); return t; }
    double Value(const std::string & track, double t, double def = NAN) const { auto it = tracks.find(track); return it == tracks.end()? def : it->second.At(t); }
    Track & Get(const std::string & track) { return tracks[track]; }
};

// the index of an animation: layers, the time of every frame and the file of every layer of every frame
// a number that goes with the frames (the rain of a storm, ...): values at times of their own, in steps (each until the
// next) or a line
struct HistoryCurve
{
    std::string name, unit;
    std::vector<double> times, values;
    bool steps = false;
};

// something that happened at a time and a place (a slope that failed)
struct HistoryEvent
{
    double t = 0.0, x = 0.0, y = 0.0;
    std::string kind, text;
};

struct History
{
    std::string type = "animation";
    std::vector<std::string> layers;
    std::vector<double> times;
    std::vector<std::vector<std::string>> files;     // [frame][layer] ("" where a layer has no file in a frame)
    std::vector<HistoryCurve> curves;
    std::vector<HistoryEvent> events;

    // the frame of a time (a new one in the order of the times)
    size_t Frame(double t)
    {
        for(size_t i = 0; i < times.size(); i++) if(times[i] == t) return i;
        size_t i = (size_t)(std::upper_bound(times.begin(),times.end(),t) - times.begin());
        times.insert(times.begin() + (long)(i),t);
        files.insert(files.begin() + (long)(i),std::vector<std::string>(layers.size()));
        return i;
    }
    size_t Layer(const std::string & name)
    {
        for(size_t i = 0; i < layers.size(); i++) if(layers[i] == name) return i;
        layers.push_back(name);
        for(auto & f : files) f.push_back("");
        return layers.size() - 1;
    }
    void Set(double t, const std::string & layer, const std::string & file) { size_t l = Layer(layer); files[Frame(t)][l] = file; }

    // a safe file name of a layer and frame
    static std::string FileName(const std::string & layer, size_t frame)
    {
        std::string s;
        for(char ch : layer) s.push_back(std::isalnum((unsigned char)(ch))? ch : '_');
        char b[32];
        std::snprintf(b,sizeof(b),"_%05d.tif",(int)(frame));
        return s + b;
    }

    static std::string Quote(const std::string & s)
    {
        std::string o = "\"";
        for(char ch : s) { if(ch == '"' || ch == '\\') o.push_back('\\'); if(ch == '\n') { o += "\\n"; continue; } o.push_back(ch); }
        return o + "\"";
    }

    // history.json (the format of the simulation history); frames where a layer is missing repeat its last file
    std::string Json() const
    {
        std::ostringstream s;
        s << std::setprecision(15);
        s << "{\n \"format\": \"fasthazard-simulation-history\",\n \"version\": 1,\n \"type\": " << Quote(type) << ",\n \"maps\": [";
        for(size_t i = 0; i < layers.size(); i++) s << (i? "," : "") << Quote(layers[i]);
        s << "],\n \"times\": [";
        for(size_t i = 0; i < times.size(); i++) s << (i? "," : "") << times[i];
        s << "],\n \"frames\": [";
        std::vector<std::string> last(layers.size());
        for(size_t i = 0; i < files.size(); i++)
        {
            s << (i? ",\n  [" : "\n  [");
            for(size_t l = 0; l < layers.size(); l++)
            {
                std::string f = l < files[i].size() && !files[i][l].empty()? files[i][l] : last[l];
                if(f.empty()) for(size_t k = i; k < files.size() && f.empty(); k++) if(l < files[k].size()) f = files[k][l];
                last[l] = f;
                s << (l? "," : "") << Quote(f);
            }
            s << "]";
        }
        s << "\n ]";
        auto numbers = [&s](const std::vector<double> & v)
        {
            s << "[";
            for(size_t i = 0; i < v.size(); i++) s << (i? "," : "") << v[i];
            s << "]";
        };
        if(!curves.empty())
        {
            s << ",\n \"curves\": [";
            for(size_t i = 0; i < curves.size(); i++)
            {
                const HistoryCurve & c = curves[i];
                s << (i? ",\n  " : "\n  ") << "{\"name\": " << Quote(c.name) << ", \"unit\": " << Quote(c.unit) << ", \"steps\": " << (c.steps? "true" : "false") << ", \"times\": ";
                numbers(c.times);
                s << ", \"values\": ";
                numbers(c.values);
                s << "}";
            }
            s << "\n ]";
        }
        if(!events.empty())
        {
            s << ",\n \"events\": [";
            for(size_t i = 0; i < events.size(); i++)
            {
                const HistoryEvent & e = events[i];
                s << (i? ",\n  " : "\n  ") << "{\"t\": " << e.t << ", \"x\": " << e.x << ", \"y\": " << e.y << ", \"kind\": " << Quote(e.kind) << ", \"text\": " << Quote(e.text) << "}";
            }
            s << "\n ]";
        }
        s << "\n}\n";
        return s.str();
    }
};

}

#endif
