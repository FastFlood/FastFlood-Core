#ifndef FHANIMEXPORT_H
#define FHANIMEXPORT_H

// Animations of the frames of a simulation (the live simulation when it has its history, or a saved history): every
// frame is shown on the map, the map is read without the panels (with the legend and a time stamp), and written as an
// animated GIF (built in) or a video through the ffmpeg of the system (fhffmpeg.h). The frames are read after they are
// drawn (FHShell::FinishExport), so the animation looks exactly as the map does.

#include <string>
#include <vector>
#include <memory>
#include <chrono>

class FHGifWriter;
class FHVideoWriter;

struct FHAnimationRequest
{
    int source = 1;                 // 0 the live simulation, 1 the saved history in the player
    std::vector<double> times;      // seconds, of every frame
    size_t first = 0, last = 0;     // the frames to write (both included)
    int every = 1;                  // every n-th frame
    std::string path;               // .gif, .mp4, .webm or .mov
    double fps = 10.0;
    int max_width = 1280;           // the map is scaled down to this width (0: as on the screen)
    int quality = 75;               // videos: 0-100
    bool loop = true;               // GIF
    bool stamp = true;              // the time on the frames
    std::string title;              // on the frames, above the time (empty: none)
    std::string ffmpeg;             // the program for videos (empty: look for it)
    std::string history;            // the folder of a saved history: the view is fitted to where its frames have values
    int history_map = 0;            // which of its maps
    bool fit = true;                // fit the view to the frames first
};

struct FHAnimationState
{
    bool active = false;
    FHAnimationRequest req;
    size_t frame = 0;               // the frame shown now
    int wait = 0;                   // frames to draw before the map is read
    bool seek_first = false;        // the first frame is still to be put on the map
    int written = 0, total = 0;
    int out_w = 0, out_h = 0;
    std::unique_ptr<FHGifWriter> gif;
    std::unique_ptr<FHVideoWriter> video;
    std::string error;
    bool cancel = false;
    std::chrono::steady_clock::time_point started;
    // the last result (for the dialog and scripts): 1 written, -1 failed or stopped
    int done = 0;
    std::string last_path, last_report;
};

FHAnimationState & FHAnimation();
// starts writing an animation (on the interface thread): the first frame is shown, then every frame is read and written
void FHAnimationBegin(const FHAnimationRequest & req);
// the ffmpeg of the settings (FFmpegPath), else the one on the system; empty when there is none
std::string FHAnimationFFmpeg();
// a time as the stamp shows it (0:12:30, 2 h 05 min, 3 d 4 h)
std::string FHAnimationTimeText(double seconds);

#endif
