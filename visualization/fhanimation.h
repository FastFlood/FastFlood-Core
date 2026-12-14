#ifndef FHANIMATION_H
#define FHANIMATION_H

/*
 * Animations of maps (on algorithms/animation/animation.h: easing, keyframed tracks, timelines and the index):
 *  - FHAnimation: a folder with a GeoTIFF of every layer of every frame and history.json, which the program plays back
 *    as a simulation history (Home > Model > History, or SimulationHistoryOpen in scripts). Frames can come in any
 *    order and from several threads; tools use it to write animated results.
 *  - scripts (FHRegisterAnimationScripting): the type Animation with a timeline, keyframed tracks (Key, Value, Ease),
 *    frames added one by one (AddFrame) or rendered in parallel by a function of the time (Render), and Save
 *  - tools (FHRegisterAnimationTools): AnimatedShading (hillshade and cast shadows of the sun over a day or a year)
 */

#include <string>
#include <vector>
#include <mutex>
#include <atomic>
#include <functional>
#include "../algorithms/animation/animation.h"

template<typename T> class GeoMap;
using GeoMapf = GeoMap<float>;
class asIScriptEngine;
struct asSFuncPtr;
using FHScriptReg = std::function<void(const char *, const asSFuncPtr &, const char *, const char *)>;

class FHAnimation
{
public:
    std::string folder;
    fhalg::Timeline timeline;
    fhalg::History history;
    std::vector<std::string> layers;            // the names of the maps a frame function returns (Render)
    std::string error;

    explicit FHAnimation(const std::string & dir = "") : folder(dir) {}

    // writes a map as the layer of the frame at a time (thread safe); false: error
    bool Add(double t, const std::string & layer, const GeoMapf * map);
    // the terrain under the frames (written once as terrain.tif; the player shades it under them)
    bool SetTerrain(const GeoMapf * dem);
    std::string terrain;                        // its file in the folder, or empty
    // writes history.json; its path, or "" with error
    std::string Save();
    size_t Frames() const { return history.times.size(); }

    void AddRef() const { m_Ref++; }
    void Release() const { if(--m_Ref == 0) delete this; }
private:
    mutable std::atomic<int> m_Ref{1};
    std::mutex m_Mutex;
};

void FHRegisterAnimationScripting(asIScriptEngine * engine, const FHScriptReg & reg);
void FHRegisterAnimationTools();

#endif
