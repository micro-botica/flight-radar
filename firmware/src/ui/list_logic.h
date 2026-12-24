#pragma once

// Pure rules of the aircraft list ("In de buurt", issue #53), free of LVGL so
// they can be tested on a PC: which aircraft are listed, the texts of a row
// and the position of the arc-shaped scroll bar.

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "altitude_band.h"
#include "model/aircraft.h"
#include "radar_logic.h"

// Layout from the style guide ("Overige schermen") and
// docs/design/schermen/lijst.png: exactly 5 rows of 60 x 320 px from y = 114.
constexpr int kListRowHeight = 60;
constexpr int kListRowWidth = 320;
constexpr int kListTop = 114;
constexpr int kListX = 80;  // (480 - 320) / 2
constexpr int kListVisibleRows = 5;
constexpr int kListViewHeight = kListRowHeight * kListVisibleRows;  // 300 px

// Rows that are kept as objects. More aircraft are counted in the title but
// not listed: the farthest ones drop off the end.
constexpr int kListMaxRows = 40;

// Scroll bar: an arc along the right edge around the screen center, 40
// degrees above and below "3 o'clock". Angles are LVGL arc angles: 0 points
// right (east) and they turn clockwise, so 320 is 40 degrees above east.
constexpr int kListArcRadius = 212;  // Center line of the arc
constexpr int kListArcWidth = 4;
constexpr int kListArcStartDeg = 320;
constexpr int kListArcSpanDeg = 80;
constexpr int kListArcMinThumbDeg = 12;  // Thumb never gets shorter than this

// The aircraft that the list shows: the same ones as the radar (flying, with
// a position, inside the range), nearest first. `list` must be sorted nearest
// first. Writes the indices into `list` of at most `maxOut` aircraft to `out`
// and returns how many aircraft qualify in total, which is the number next to
// the title (it can be larger than `maxOut`).
inline int listCollect(const Aircraft* list, int count, int rangeKm, int* out, int maxOut) {
  int total = 0;
  for (int i = 0; i < count; i++) {
    if (!radarShowsAircraft(list[i], rangeKm)) continue;
    if (total < maxOut) out[total] = i;
    total++;
  }
  return total;
}

// Whether the number next to the title is known. During "Geen gegevens"
// (`failing`: fetching fails) and before the first list, an empty list says
// nothing about the sky: then no number shows, because a 0 means that really
// nothing flies (style guide, "Aantal vliegtuigen linksboven"). Aircraft that
// are still listed while fetching fails are counted, as on the radar.
constexpr bool listCountKnown(bool hasData, int total, bool failing) {
  return total > 0 || (hasData && !failing);
}

// The line in an empty list. nullptr while the first data is still on its way.
constexpr const char* listEmptyText(bool hasData, bool failing) {
  return failing   ? "Geen gegevens"
         : hasData ? "Geen vliegtuigen in de buurt"
                   : nullptr;
}

// Altitude as in the design: rounded to 100 m with a Dutch thousands point,
// for example "1.600 m" or "800 m". Below zero (pressure altitude near
// Schiphol can be) reads "0 m".
inline void listFormatAltitude(int meters, char* out, size_t size) {
  if (meters < 0) meters = 0;
  const int rounded = (meters + 50) / 100 * 100;
  if (rounded >= 1000) {
    snprintf(out, size, "%d.%03d m", rounded / 1000, rounded % 1000);
  } else {
    snprintf(out, size, "%d m", rounded);
  }
}

// Distance: whole kilometers from 10 km ("17 km"), closer by one decimal
// with a Dutch comma ("4,5 km"), because there a kilometer is a big step.
inline void listFormatDistance(float km, char* out, size_t size) {
  if (km < 0.0f) km = 0.0f;
  const int tenths = static_cast<int>(km * 10.0f + 0.5f);
  if (tenths < 100) {
    snprintf(out, size, "%d,%d km", tenths / 10, tenths % 10);
  } else {
    snprintf(out, size, "%d km", (tenths + 5) / 10);
  }
}

// Everything one row shows.
struct ListRow {
  char callsign[12];  // Callsign, else registration, else ICAO address
  char detail[32];    // "B738 · 1.600 m", or only the altitude without type
  char distance[12];  // "17 km"
  int band;           // Altitude color index 0 to 4 (altitude_band.h)
  int headingDeg;     // Icon direction, 0 is north
};

inline void listRowFor(const Aircraft& a, ListRow& row) {
  const char* name = a.callsign[0] != '\0'       ? a.callsign
                     : a.registration[0] != '\0' ? a.registration
                                                 : a.icao;
  snprintf(row.callsign, sizeof(row.callsign), "%s", name);

  char altitude[16];
  listFormatAltitude(aircraftAltitudeMeters(a), altitude, sizeof(altitude));
  if (a.type[0] != '\0') {
    // U+00B7 middle dot, as in the design ("Boeing 737 · 800 m").
    snprintf(row.detail, sizeof(row.detail), "%s \xC2\xB7 %s", a.type, altitude);
  } else {
    snprintf(row.detail, sizeof(row.detail), "%s", altitude);
  }

  listFormatDistance(a.distanceKm, row.distance, sizeof(row.distance));
  row.band = aircraftAltitudeBand(a);
  row.headingDeg = ((a.trackDeg % 360) + 360) % 360;
}

// Furthest the list can scroll, in px. 0 when all rows fit.
constexpr int listMaxScroll(int rowCount) {
  return rowCount * kListRowHeight > kListViewHeight ? rowCount * kListRowHeight - kListViewHeight
                                                     : 0;
}

// Where the scroll bar thumb sits on the arc. Angles as kListArcStartDeg; the
// end can pass 360, which LVGL draws across "3 o'clock" as expected.
struct ListArcThumb {
  bool visible;  // false when everything fits: then there is no scroll bar
  int startDeg;
  int endDeg;
};

// The thumb length is the visible share of the list (at least
// kListArcMinThumbDeg); its position follows `scrollY`, the number of pixels
// scrolled down (0 is the top), clamped to the ends.
inline ListArcThumb listArcThumb(int rowCount, int scrollY) {
  ListArcThumb t = {false, kListArcStartDeg, kListArcStartDeg + kListArcSpanDeg};
  const int maxScroll = listMaxScroll(rowCount);
  if (maxScroll <= 0) return t;
  t.visible = true;
  const int content = rowCount * kListRowHeight;
  int thumb = (kListArcSpanDeg * kListViewHeight + content / 2) / content;
  if (thumb < kListArcMinThumbDeg) thumb = kListArcMinThumbDeg;
  if (scrollY < 0) scrollY = 0;
  if (scrollY > maxScroll) scrollY = maxScroll;
  const int travel = kListArcSpanDeg - thumb;
  t.startDeg = kListArcStartDeg + (travel * scrollY + maxScroll / 2) / maxScroll;
  t.endDeg = t.startDeg + thumb;
  return t;
}
