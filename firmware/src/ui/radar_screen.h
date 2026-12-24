#pragma once

#include <lvgl.h>

#include "clock_logic.h"
#include "radar_logic.h"
#include "radar_notice.h"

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

// Shows the radar for day, night or "location estimated". Night (style guide,
// "Nachtmodus", docs/design/schermen/nacht.png): black background, only the
// rings and labels at half range and full range, a grey N without the arrow, a
// grey home dot without its ring, only the sweep line at 14 s per revolution,
// 3 callsigns, dimmed aircraft, a moon instead of the count, and the notices
// in their night colors. Safe to call before radarCreate().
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
// range. Set it to false when the data is thrown away (a new place or range:
// also empty the list with radarSetAircraft()) and to true when a new list
// arrives. Which notice shows under the home point follows from this (style
// guide v5, "Meldingen op de radar", rules in radar_notice_logic.h):
//   - no data and no aircraft: after 0.8 s "Vliegtuigen zoeken" (7f), which
//     then stays at least 1 s; aircraft that arrive meanwhile wait for it
//   - data but no aircraft in range: "Geen vliegtuigen in bereik" (7d) with
//     the range and a "Bereik vergroten" button
// The count top left shows only a grey icon while it is not known. Safe to
// call before radarCreate().
void radarSetHasData(bool hasData);

// While the postcode of the active profile is being looked up, the second
// line of "Vliegtuigen zoeken" reads "Postcode opzoeken" instead of the range.
void radarSetLookingUpPostcode(bool lookingUp);

// "Geen gegevens" (7g, #14): fetching fails. Shows when `failing` is true and
// no aircraft are left on the radar, above all other notices, with `line`
// (for example "Geen internet, opnieuw over 30 s") and an "Opnieuw" button
// that is hidden, tappable or disabled. radarNoDataView() in
// radar_no_data_logic.h decides all three. Call it again to update the line
// (cheap: only a change redraws), and with false once fetching works again.
// Safe to call before radarCreate().
void radarSetNoData(bool failing, const char* line, RadarNoticeButton button);

// No new aircraft data for a while (style guide, "Vliegtuigen zonder nieuwe
// gegevens", rules in radar_no_data_logic.h): the aircraft, their callsigns
// and the count top left are drawn in Gedempt until fresh data arrives. Safe
// to call before radarCreate().
void radarSetStale(bool stale);

// Called when "Opnieuw" of "Geen gegevens" is tapped (only while enabled).
using RadarRetryCallback = void (*)();
void radarOnRetry(RadarRetryCallback callback);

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

// "Locatie geschat" (#71): the location comes from the IP address because no
// profile has a postcode location. Shows the pill "Locatie geschat" at the
// place of "40 km" (that ring label is hidden), the home point in Let op with
// a 46 px ring, and for kRadarLocationNoticeMs a card under the home point
// with `title` (why it is estimated) and how accurate it is. Tapping the pill
// shows the card again. Safe to call before radarCreate().
void radarSetLocationEstimated(bool estimated, const char* title);

// Shows the time top right on the radar ("14:32", "--:--" while the time is
// unknown), from the same data as the clock screen. Cheap to call every loop:
// the label is only redrawn when the minute changes. Safe to call before
// radarCreate().
void radarSetClock(const ClockData& data);
