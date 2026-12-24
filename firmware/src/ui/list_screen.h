#pragma once

#include <lvgl.h>

#include "list_logic.h"

// Aircraft list "In de buurt" (issue #53, docs/design/schermen/lijst.png):
// the aircraft around the profile, nearest first, in rows of 60 px with the
// icon in its altitude color turned to its heading, callsign, type and
// altitude, and distance. The number of aircraft sits next to the title. The
// rows scroll with touch; an arc along the right edge shows where you are.
// The X button or a swipe down (at the top of the list) goes back to the radar.

// Builds the screen inside `screen`. Called once by navInit().
void listScreenCreate(lv_obj_t* screen);

// Shows a new aircraft list. `list` must be sorted nearest first; only the
// aircraft the radar shows at `rangeKm` are listed (listCollect()). Cheap to
// call often: only rows that changed are redrawn. Safe to call before
// listScreenCreate(): the list is then shown when the screen is built.
void listScreenSetAircraft(const Aircraft* list, int count, int rangeKm);

// Empties the list and goes back to "no data yet": no rows and no "Geen
// vliegtuigen in de buurt", because nothing is known about the sky. Used when
// the data is thrown away (another place) or too old (issue #14).
void listScreenClear();

// "Geen gegevens" (issue #14): fetching the aircraft fails. An empty list then
// shows "Geen gegevens" and no number next to the title, instead of 0
// (listCountKnown()). Cheap to call every loop.
void listScreenSetNoData(bool failing);

// No new data for a while: icons, callsigns and the count in Gedempt, like on
// the radar (radarSetStale()). Cheap to call every loop.
void listScreenSetStale(bool stale);

// Jumps back to the first row. Navigation calls this when the list opens.
void listScreenScrollToTop();

// Called with the aircraft of a row when that row is tapped. Navigation opens
// the detail card with it (issue #20); without a callback a tap does nothing.
using ListSelectFn = void (*)(const Aircraft& aircraft);
void listOnSelect(ListSelectFn fn);
