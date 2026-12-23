#pragma once

// Pure rules of the detail card (issue #20, docs/design/schermen/detail.png),
// free of LVGL so they can be tested on a PC: the texts on the card, paging
// through the aircraft and which aircraft a tap on the radar picks.

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "altitude_band.h"
#include "list_logic.h"
#include "model/aircraft.h"
#include "model/airlines.h"

// Layout, measured from docs/design/schermen/detail.png (600 px wide, so
// 0.8 times the screen) and the style guide ("Overige schermen"). Values
// are screen pixels; y is the top of the element unless noted.
constexpr int kDetailCloseY = 19;          // Round close button, 48 px, top center
constexpr int kDetailArcRadius = 200;      // Center line of the altitude arc
constexpr int kDetailArcWidth = 4;
constexpr int kDetailArcHalfDeg = 32;      // The arc runs 32 degrees left and right of north
constexpr int kDetailArcGapHalfDeg = 10;   // Gap around the close button
constexpr int kDetailTitleY = 76;          // Icon and callsign row, 56 px high
constexpr int kDetailTitleHeight = 56;
constexpr int kDetailIconSize = 28;
constexpr int kDetailIconGap = 12;
constexpr int kDetailAirlineY = 135;       // Inter 18, white
constexpr int kDetailSubtitleY = 160;      // Inter 15, Gedempt: type and registration
constexpr int kDetailTextWidth = 300;
constexpr int kDetailTileX = 82;           // Four tiles of 153 x 92 in a 2 x 2 grid
constexpr int kDetailTileY = 192;
constexpr int kDetailTileWidth = 153;
constexpr int kDetailTileHeight = 92;
constexpr int kDetailTileGap = 10;
constexpr int kDetailTileRadius = 14;
constexpr int kDetailTilePadX = 14;
constexpr int kDetailTileLabelY = 10;      // Inter 15, Gedempt
constexpr int kDetailTileValueY = 28;      // Space Grotesk 26 with the unit next to it
constexpr int kDetailTileSubY = 64;        // Inter 15
constexpr int kDetailTrackArrowSize = 16;  // Arrow next to the direction, in Accent
constexpr int kDetailPageButtonX = 22;     // Left edge of the left arrow button
constexpr int kDetailPageButtonY = 264;    // Top of both arrow buttons, 48 px
constexpr int kDetailPositionY = 397;      // "1 van 3 · dichtstbij", Inter 15, Gedempt

// Most aircraft the card pages through: the same ones the radar shows.
constexpr int kDetailMaxAircraft = 64;

// Dutch name of the compass direction of `deg` (0 is north), in eight steps.
inline const char* detailCompassName(int deg) {
  static const char* const kNames[8] = {"Noord", "Noordoost", "Oost", "Zuidoost",
                                        "Zuid",  "Zuidwest",  "West", "Noordwest"};
  deg = ((deg % 360) + 360) % 360;
  return kNames[((deg + 22) / 45) % 8];
}

// Everything the card shows for one aircraft. Values and their units are
// separate texts: the value is in the big font, the unit small next to it.
struct DetailTexts {
  char callsign[12];   // Callsign, else registration, else ICAO address
  char airline[32];    // Empty when unknown
  char subtitle[48];   // "Boeing 737-800 · PH-BXA"; parts that are unknown are left out
  char altitude[12];   // "800", "1.600"
  const char* trend;   // "Stijgend", "Dalend" or "Horizontaal"
  bool trendColored;   // Climbing and descending are shown in the altitude color
  char speed[8];       // "290" (km/h)
  char knots[16];      // "157 knopen"
  char distance[8];    // "14" or "4,5"
  const char* distanceDirection;  // Where the aircraft is, seen from home: "Zuidwest"
  char track[8];       // "40°"
  const char* trackDirection;     // Where it flies to: "Noordoost"
  int trackDeg;        // 0 to 359, for the arrow
  int band;            // Altitude color index 0 to 4
};

inline void detailTextsFor(const Aircraft& a, DetailTexts& t) {
  const char* name = a.callsign[0] != '\0'       ? a.callsign
                     : a.registration[0] != '\0' ? a.registration
                                                 : a.icao;
  snprintf(t.callsign, sizeof(t.callsign), "%s", name);

  const char* airline = airlineName(a.callsign);
  if (airline == nullptr) airline = a.airline;  // Operator from the data, often empty
  snprintf(t.airline, sizeof(t.airline), "%s", airline);

  const char* type = a.typeName[0] != '\0' ? a.typeName : a.type;
  if (type[0] != '\0' && a.registration[0] != '\0') {
    // U+00B7 middle dot, as in the design.
    snprintf(t.subtitle, sizeof(t.subtitle), "%s \xC2\xB7 %s", type, a.registration);
  } else {
    snprintf(t.subtitle, sizeof(t.subtitle), "%s", type[0] != '\0' ? type : a.registration);
  }

  // Same rounding as the list: 100 m steps with a Dutch thousands point.
  char altitude[16];
  listFormatAltitude(aircraftAltitudeMeters(a), altitude, sizeof(altitude));
  const size_t len = strlen(altitude);
  if (len > 2) altitude[len - 2] = '\0';  // Drop " m": the unit is a separate label
  snprintf(t.altitude, sizeof(t.altitude), "%s", altitude);

  switch (a.trend) {
    case VerticalTrend::Climbing: t.trend = "Stijgend"; break;
    case VerticalTrend::Descending: t.trend = "Dalend"; break;
    default: t.trend = "Horizontaal"; break;
  }
  t.trendColored = a.trend != VerticalTrend::Level;

  const int knots = a.groundSpeedKt < 0 ? 0 : a.groundSpeedKt;
  snprintf(t.speed, sizeof(t.speed), "%d", (knots * 1852 + 500) / 1000);
  snprintf(t.knots, sizeof(t.knots), "%d knopen", knots);

  char distance[16];
  listFormatDistance(a.distanceKm, distance, sizeof(distance));
  const size_t dlen = strlen(distance);
  if (dlen > 3) distance[dlen - 3] = '\0';  // Drop " km"
  snprintf(t.distance, sizeof(t.distance), "%s", distance);
  t.distanceDirection = detailCompassName(a.bearingDeg);

  t.trackDeg = ((a.trackDeg % 360) + 360) % 360;
  snprintf(t.track, sizeof(t.track), "%d\xC2\xB0", t.trackDeg);  // U+00B0 degree sign
  t.trackDirection = detailCompassName(t.trackDeg);
  t.band = aircraftAltitudeBand(a);
}

// "1 van 3 · dichtstbij" for the nearest aircraft, else "2 van 3". `index`
// counts from 0 and the list is sorted nearest first.
inline void detailFormatPosition(int index, int count, char* out, size_t size) {
  if (index == 0) {
    snprintf(out, size, "%d van %d \xC2\xB7 dichtstbij", index + 1, count);
  } else {
    snprintf(out, size, "%d van %d", index + 1, count);
  }
}

// Index in `list` of the aircraft with ICAO address `icao`, or -1.
inline int detailFindIndex(const Aircraft* list, int count, const char* icao) {
  if (icao == nullptr || icao[0] == '\0') return -1;
  for (int i = 0; i < count; i++) {
    if (strcmp(list[i].icao, icao) == 0) return i;
  }
  return -1;
}

// The aircraft after (`step` 1) or before (`step` -1) `index`, going round
// at the ends.
constexpr int detailPageIndex(int index, int count, int step) {
  return count <= 0 ? 0 : (((index + step) % count) + count) % count;
}

// A tap on the radar at (x, y): which aircraft it picks. Aircraft k sits at
// (xs[k], ys[k]) and is hit when the tap is inside its touch area, a square
// of 2 * half px around it. Where touch areas overlap the nearest aircraft
// wins (style guide: "Bij overlap op de radar kiest een tik het
// dichtstbijzijnde vliegtuig"). Returns k, or -1 when nothing is hit.
inline int detailPickNearest(const int* xs, const int* ys, int count, int x, int y, int half) {
  int best = -1;
  long bestDist = 0;
  for (int k = 0; k < count; k++) {
    const int dx = xs[k] - x;
    const int dy = ys[k] - y;
    if (dx < -half || dx > half || dy < -half || dy > half) continue;
    const long dist = static_cast<long>(dx) * dx + static_cast<long>(dy) * dy;
    if (best < 0 || dist < bestDist) {
      best = k;
      bestDist = dist;
    }
  }
  return best;
}
