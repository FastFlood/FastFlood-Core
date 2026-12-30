#ifndef FHTIMELINE_H
#define FHTIMELINE_H

/*
 * Things over time, drawn as a strip: the rain as bars from the top, other numbers as lines, what happened as marks.
 *  - FHTimelineStrip: over the frames of a saved run, with the time of the frame; a click or a drag goes to a time
 *  - FHStormField: the editor of a storm (rain and wind over time) in the form of a model: a storm to begin with, points
 *    to drag in the strip, and the rows as numbers
 */

#include "../../algorithms/animation/animation.h"

#include <string>
#include <vector>

// draws the curves and events between two times (s); now: a line at this time. True when a time is chosen (into now)
bool FHTimelineStrip(const char * id, const std::vector<fhalg::HistoryCurve> & curves, const std::vector<fhalg::HistoryEvent> & events,
                     double t0, double t1, double & now, float height);

// the editor of the text of a storm (experimental/multihazard/mhstorm.h), empty: none; true when it changed
bool FHStormField(std::string & text);

#endif
