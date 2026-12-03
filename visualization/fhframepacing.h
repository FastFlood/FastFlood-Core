#ifndef FHFRAMEPACING_H
#define FHFRAMEPACING_H

/*
 * How often the window is drawn and its input is read. While the user works (input in the last second) or something
 * moves (an animation of the interface asks for frames), every frame of the display is drawn (vsync, at most 240 per
 * second) and the input is read every few milliseconds, so the interface follows the mouse at once. When nothing
 * happens it is drawn 30 times a second, as before (results that come in, tiles that load), and costs little.
 *  FHNoteInput      in the callbacks of the input (keys, mouse, scroll, text, drops, resizes)
 *  FHRequestFrames  from animations: full speed for the given time
 *  FHFrameActive    for the loops: whether to run at full speed now
 */

#include <atomic>
#include <chrono>
#include <algorithm>

namespace fhpace
{

inline double Now()
{
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// until when to run at full speed (seconds of Now)
inline std::atomic<double> & ActiveUntil()
{
    static std::atomic<double> t{0.0};
    return t;
}

// the time of full speed after input (s)
const double AFTER_INPUT = 1.0;
// the shortest frame (s): 240 frames a second at most (when vsync is off)
const double MIN_FRAME = 1.0 / 240.0;
// the frame when nothing happens (s)
const double IDLE_FRAME = 1.0 / 30.0;
// how often the input is read at full speed and when idle (s)
const double INPUT_ACTIVE = 0.004;
const double INPUT_IDLE = 0.016;

} // namespace fhpace

// full speed for seconds from now (keeps a later end)
inline void FHRequestFrames(double seconds)
{
    double until = fhpace::Now() + seconds;
    std::atomic<double> & a = fhpace::ActiveUntil();
    double cur = a.load();
    while(cur < until && !a.compare_exchange_weak(cur,until)) {}
}

inline void FHNoteInput()
{
    FHRequestFrames(fhpace::AFTER_INPUT);
}

inline bool FHFrameActive()
{
    return fhpace::Now() < fhpace::ActiveUntil().load();
}

#endif // FHFRAMEPACING_H
