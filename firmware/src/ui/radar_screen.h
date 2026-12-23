#pragma once

#include <lvgl.h>

#include "radar_logic.h"

// Radar screen (style guide, "Radarscherm" and "Ringlabels"): four range
// rings with labels, the north indicator, the home point in the center and
// the turning sweep.
//
// Everything is drawn in fixed layers, from bottom to top: rings, sweep, ring
// labels, aircraft, callsigns, edge info (N, north arrow, count, time, page
// dots). New radar parts go into their layer with radarLayer(), so the order
// stays right whatever is created first.

enum class RadarLayer {
  Rings,
  Sweep,
  RingLabels,
  Aircraft,
  Callsigns,
  EdgeInfo,
};

// Draws the radar background on `screen`. Called once by navInit().
void radarCreate(lv_obj_t* screen);

// The full-screen container of a layer, to add radar parts to. Only valid
// after radarCreate().
lv_obj_t* radarLayer(RadarLayer layer);

// Sets the range in km (20, 40 or 80) and updates the ring labels. Safe to
// call before radarCreate(): the range is then used when the screen is built.
void radarSetRange(int rangeKm);

// Shows the ring labels for day, night or "location estimated" (which labels
// are visible and their colors). Night also switches the sweep to night: only
// the line, in the night color, 14 s per revolution. Safe to call before
// radarCreate().
void radarSetLabelMode(RadarLabelMode mode);

// Writes the screen areas of the visible ring label boxes into `out` (at most
// `max`) and returns how many were written. Callsign placement passes these
// to radarCallsignBlocked(), so a callsign never covers a ring label.
int radarRingLabelAreas(RadarRect* out, int max);

// Shows the aircraft on the radar: an icon turned to its track and colored by
// altitude, and the callsign of the nearest ones. `list` must be sorted
// nearest first (aircraftparser::parse() does that); only the first
// kRadarMaxAircraft are used. The same objects are moved on every update, so
// the radar does not flicker. Safe to call before radarCreate(): the list is
// then shown when the screen is built.
constexpr int kRadarMaxAircraft = 64;
void radarSetAircraft(const Aircraft* list, int count);

// Tells the radar whether aircraft data has arrived for the current place and
// range. With data but no aircraft shown, the radar shows "Geen vliegtuigen in
// bereik" with the range and a "Bereik vergroten" button
// (radarShowsNoAircraft()). Set it to false when the data is thrown away (a
// new place or range) and to true when a new list arrives. Safe to call
// before radarCreate().
void radarSetHasData(bool hasData);

// Called with the next larger range (radarNextRangeKm()) when "Bereik
// vergroten" is tapped. The radar does not change its range by itself: the
// callback decides, and calls radarSetRange() when it agrees. The button is
// hidden when there is no larger range or no callback.
using RadarRangeRequestCallback = void (*)(int nextRangeKm);
void radarOnRangeRequest(RadarRangeRequestCallback callback);

// Called with the aircraft that was tapped on the radar. Where touch areas
// overlap, the aircraft nearest to the finger is picked. Opens the detail
// card (issue #20); without a callback a tap does nothing.
using RadarSelectCallback = void (*)(const Aircraft& aircraft);
void radarOnSelect(RadarSelectCallback callback);

// Stops the turning sweep while something covers the whole radar (the
// detail card), so the hidden radar is not redrawn 25 times a second. On
// resume the sweep jumps to where it would be by now.
void radarSetSweepPaused(bool paused);
