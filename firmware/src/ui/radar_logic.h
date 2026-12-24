#pragma once

// Pure radar rules, free of LVGL so they can be tested on a PC.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "model/aircraft.h"

constexpr int kRadarRingCount = 4;
constexpr int kRadarDefaultRangeKm = 40;

// Radar geometry in screen pixels, the same as theme::kCenter and
// theme::kContentRadius (radar_screen.cpp checks that they match).
constexpr int kRadarCenterPx = 240;
constexpr int kRadarRadiusPx = 180;  // The outer ring: the range itself

// Where something sits on the radar. `visible` is false when it falls outside
// the range (or has no position): such aircraft are not drawn.
struct RadarPoint {
  int x;
  int y;
  bool visible;
};

// Screen position of a point at `distanceKm` from home in direction
// `bearingDeg` (0 is north, clockwise), at the given range. North is up, so
// east is to the right. The scale is kRadarRadiusPx / rangeKm pixels per km:
// 4.5 px per km at 40 km. A point exactly on the outer ring is still visible.
inline RadarPoint radarProject(float distanceKm, float bearingDeg, int rangeKm) {
  RadarPoint p = {kRadarCenterPx, kRadarCenterPx, false};
  if (rangeKm <= 0 || !(distanceKm >= 0.0f) || distanceKm > static_cast<float>(rangeKm)) {
    return p;
  }
  const float radiusPx = distanceKm * kRadarRadiusPx / static_cast<float>(rangeKm);
  const float rad = bearingDeg * static_cast<float>(M_PI) / 180.0f;
  p.x = kRadarCenterPx + static_cast<int>(lroundf(radiusPx * sinf(rad)));
  p.y = kRadarCenterPx - static_cast<int>(lroundf(radiusPx * cosf(rad)));
  p.visible = true;
  return p;
}

// Screen position of an aircraft, from the distance and bearing that
// aircraftDerive() filled in. Not visible without a position.
inline RadarPoint radarProject(const Aircraft& a, int rangeKm) {
  if (!a.hasPosition) return {kRadarCenterPx, kRadarCenterPx, false};
  return radarProject(a.distanceKm, static_cast<float>(a.bearingDeg), rangeKm);
}

// Distance in km of ring 0 to 3 at the given range. The outer ring is the
// range itself, the others are a quarter, half and three quarters of it.
constexpr int radarRingKm(int rangeKm, int ring) {
  return rangeKm * (ring + 1) / kRadarRingCount;
}

// Which radar variant the ring labels are shown for (style guide v3,
// "Ringlabels").
enum class RadarLabelMode {
  Day,                // "20", "30" and "40 km"
  Night,              // Only "20" and "40 km"
  LocationEstimated,  // Only "20" and "30": the warning pill sits where "40 km" is
};

// Top of the label box of a ring, for a ring of the given radius: centered on
// the north axis, just inside its own ring. Rule: y = 240 - radius + 4.
constexpr int radarRingLabelTopY(int radius) { return 240 - radius + 4; }

// Whether ring 0 to 3 shows its label in the given mode. Ring 0 (10 km at the
// 40 km range) never has a label.
constexpr bool radarRingLabelVisible(int ring, RadarLabelMode mode) {
  if (ring <= 0 || ring >= kRadarRingCount) return false;
  switch (mode) {
    case RadarLabelMode::Night: return ring == 1 || ring == 3;
    case RadarLabelMode::LocationEstimated: return ring == 1 || ring == 2;
    default: return true;
  }
}

// Whether the line of ring 0 to 3 shows: all four by day, at night only the
// rings at half range and full range (20 and 40 km at the 40 km range).
constexpr bool radarRingVisible(int ring, bool night) {
  return ring >= 0 && ring < kRadarRingCount && (!night || ring == 1 || ring == 3);
}

// Screen rectangle with inclusive corners, like lv_area_t.
struct RadarRect {
  int x1;
  int y1;
  int x2;
  int y2;
};

constexpr bool radarRectsOverlap(const RadarRect& a, const RadarRect& b) {
  return a.x1 <= b.x2 && b.x1 <= a.x2 && a.y1 <= b.y2 && b.y1 <= a.y2;
}

// The overlap rule for callsigns treats the ring labels as obstacles: a
// callsign may not be placed where it touches any visible ring label box.
inline bool radarCallsignBlocked(const RadarRect& callsign, const RadarRect* labels,
                                 int labelCount) {
  for (int i = 0; i < labelCount; i++) {
    if (radarRectsOverlap(callsign, labels[i])) return true;
  }
  return false;
}

// Writes the label of a ring into `out`: "" for ring 0 (it has no label),
// the plain number for rings 1 and 2, and "<n> km" for the outer ring.
// At a range of 40 km that gives "", "20", "30" and "40 km".
inline void radarRingLabel(int rangeKm, int ring, char* out, size_t size) {
  if (size == 0) return;
  if (ring <= 0 || ring >= kRadarRingCount) {
    out[0] = '\0';
    return;
  }
  const int km = radarRingKm(rangeKm, ring);
  if (ring == kRadarRingCount - 1) {
    snprintf(out, size, "%d km", km);
  } else {
    snprintf(out, size, "%d", km);
  }
}

// ---- Aircraft on the radar (style guide, "Radarscherm") ----

// Whether the radar shows an aircraft: it has a position inside the range and
// is flying. Aircraft on the ground are left out: around an airport they pile
// up into one blob and would take the callsigns away from flying aircraft.
// The aircraft count on the clock uses the same rule.
inline bool radarShowsAircraft(const Aircraft& a, int rangeKm) {
  return !a.onGround && radarProject(a, rangeKm).visible;
}

// Number of aircraft the radar shows from `list` (radarShowsAircraft()). The
// aircraft count on the clock is the same number.
inline int radarCountAircraft(const Aircraft* list, int count, int rangeKm) {
  int n = 0;
  for (int i = 0; i < count; i++) {
    if (radarShowsAircraft(list[i], rangeKm)) n++;
  }
  return n;
}

// ---- No aircraft in range (style guide, "Geen vliegtuigen in bereik") ----

// The ranges the radar can show, smallest first (settings: 20, 40 or 80 km).
constexpr int kRadarRangesKm[] = {20, 40, 80};
constexpr int kRadarRangeCount = sizeof(kRadarRangesKm) / sizeof(kRadarRangesKm[0]);

// The next larger range after `rangeKm`: 20 gives 40, 40 gives 80. Returns 0
// when there is no larger range (80 km or more), then the "Bereik vergroten"
// button is not shown.
constexpr int radarNextRangeKm(int rangeKm) {
  for (int i = 0; i < kRadarRangeCount; i++) {
    if (kRadarRangesKm[i] > rangeKm) return kRadarRangesKm[i];
  }
  return 0;
}

// Whether the radar shows the "Geen vliegtuigen in bereik" message: only when
// aircraft data has arrived (`hasData`: a fetch succeeded for the current
// place and range) and none of it is shown on the radar. Before the first
// data arrives the radar stays empty without a message, because then it is
// not known yet whether anything is flying.
constexpr bool radarShowsNoAircraft(bool hasData, int shownCount) {
  return hasData && shownCount == 0;
}

// The line under the message: "Binnen 40 km is het stil".
inline void radarNoAircraftSubtitle(int rangeKm, char* out, size_t size) {
  if (size == 0) return;
  snprintf(out, size, "Binnen %d km is het stil", rangeKm);
}

// "Locatie geschat" (#71): the location comes from the IP address, not from a
// postcode. The ring labels then follow the LocationEstimated mode, also at
// night, because the warning pill sits where "40 km" is.
constexpr RadarLabelMode radarEffectiveLabelMode(RadarLabelMode mode, bool estimated) {
  return estimated ? RadarLabelMode::LocationEstimated : mode;
}

// How long the notice card under the home point stays after the location
// became estimated, or after the pill was tapped.
constexpr uint32_t kRadarLocationNoticeMs = 20000;

// Whether the notice card shows: while the location is estimated, for
// kRadarLocationNoticeMs after `shownAtMs`, and not while `noAircraftShown`, a
// notice that goes first, shows in the same place. The radar passes false
// and lets radarChooseNotice() (radar_notice_logic.h) decide: "Geen gegevens"
// and "Vliegtuigen zoeken" go before the card, "Geen vliegtuigen in bereik"
// after it (style guide v5).
constexpr bool radarShowsLocationNotice(bool estimated, uint32_t shownAtMs, uint32_t nowMs,
                                        bool noAircraftShown) {
  return estimated && !noAircraftShown && nowMs - shownAtMs < kRadarLocationNoticeMs;
}

constexpr int kRadarIconSizeLabeled = 26;  // Icon with a callsign
constexpr int kRadarIconSize = 22;         // Icon without a callsign
constexpr int kRadarCallsignOffsetX = 16;  // From the center of the icon
constexpr int kRadarCallsignFlipX = 320;   // From this x the callsign goes left
constexpr int kRadarMaxLabels = 4;         // Day: the 4 nearest aircraft
constexpr int kRadarMaxLabelsNight = 3;

// Where one aircraft is drawn.
struct RadarBlip {
  int index;      // Position of the aircraft in the input list
  int x;          // Center of the icon
  int y;
  int iconSize;   // kRadarIconSizeLabeled or kRadarIconSize
  bool labeled;   // Shows its callsign
  bool labelLeft;  // The callsign is left of the icon
  RadarRect label;  // Screen area of the callsign, when labeled
};

// Side hints for radarPlaceAircraft(): which side an aircraft's callsign was
// on in the previous update, so it can stay there.
constexpr signed char kRadarNoHint = -1;
constexpr signed char kRadarHintRight = 0;
constexpr signed char kRadarHintLeft = 1;

// Callsigns must stay this far inside the round screen: 240 px minus the
// 10 px margin to the edge (style guide, "Afmetingen en afspraken").
constexpr int kRadarSafeRadiusPx = 230;

// Area of a callsign `width` x `height` px next to an icon at (x, y), on the
// right (16 px right of the center) or on the left (16 px left of it, right
// aligned). Vertically centered on the icon.
constexpr RadarRect radarCallsignRectSide(int x, int y, int width, int height, bool left) {
  return left ? RadarRect{x - kRadarCallsignOffsetX - width + 1, y - height / 2,
                          x - kRadarCallsignOffsetX, y - height / 2 + height - 1}
              : RadarRect{x + kRadarCallsignOffsetX, y - height / 2,
                          x + kRadarCallsignOffsetX + width - 1, y - height / 2 + height - 1};
}

// The preferred place of a callsign: right of the icon, or left of it when
// the icon sits at x = 320 or further right.
constexpr RadarRect radarCallsignRect(int x, int y, int width, int height) {
  return radarCallsignRectSide(x, y, width, height, x >= kRadarCallsignFlipX);
}

constexpr bool radarPointOnScreen(int x, int y) {
  return (x - kRadarCenterPx) * (x - kRadarCenterPx) + (y - kRadarCenterPx) * (y - kRadarCenterPx) <=
         kRadarSafeRadiusPx * kRadarSafeRadiusPx;
}

// Whether all corners of `r` are inside the safe circle of the screen.
constexpr bool radarRectOnScreen(const RadarRect& r) {
  return radarPointOnScreen(r.x1, r.y1) && radarPointOnScreen(r.x2, r.y1) &&
         radarPointOnScreen(r.x1, r.y2) && radarPointOnScreen(r.x2, r.y2);
}

constexpr RadarRect radarIconRect(int x, int y, int size) {
  return {x - size / 2, y - size / 2, x - size / 2 + size - 1, y - size / 2 + size - 1};
}

// Decides where every aircraft goes and which ones show their callsign.
//
// `list` must be sorted nearest first (aircraftparser::parse() does that).
// Aircraft outside the range, without a position or on the ground are left
// out (radarShowsAircraft()). At most `maxLabels` callsigns are shown:
//
// 1. Aircraft that had a callsign in the previous update keep it, on the same
//    side, as long as that side is free (`hints[i]` is the side of list[i],
//    kRadarNoHint when it had none; pass nullptr for no hints). This keeps
//    callsigns from jumping around while the aircraft move.
// 2. The other places go to the nearest aircraft with a callsign.
//
// A callsign first tries its own side (right of the icon, left from x = 320,
// or its previous side), then the other side. A side is taken when the
// callsign would touch an obstacle (ring labels, the home point), another
// callsign or another icon, or would leave the round screen. When both sides
// are taken, the place goes to the next aircraft. Only labeled aircraft get
// the bigger icon (unless `smallIcons`, used at night). `labelWidths[i]` is
// the text width of the callsign of list[i] in px, `labelHeight` the line
// height of the font.
//
// Writes at most `maxOut` blips into `out` and returns how many.
inline int radarPlaceAircraft(const Aircraft* list, int count, int rangeKm, int maxLabels,
                              bool smallIcons, const int* labelWidths, int labelHeight,
                              const RadarRect* obstacles, int obstacleCount,
                              const signed char* hints, RadarBlip* out, int maxOut) {
  int n = 0;
  for (int i = 0; i < count && n < maxOut; i++) {
    if (!radarShowsAircraft(list[i], rangeKm)) continue;
    const RadarPoint p = radarProject(list[i], rangeKm);
    RadarBlip& b = out[n++];
    b.index = i;
    b.x = p.x;
    b.y = p.y;
    b.labeled = false;
    b.labelLeft = b.x >= kRadarCallsignFlipX;
    b.iconSize = kRadarIconSize;
    b.label = radarCallsignRect(b.x, b.y, labelWidths[i], labelHeight);
  }

  // Whether a callsign at `r` for blip `self` is free. Other icons count at
  // their largest size, so an icon that grows when it gets its own callsign
  // later never ends up under this one.
  auto isFree = [&](const RadarRect& r, int self) {
    if (!radarRectOnScreen(r) || radarCallsignBlocked(r, obstacles, obstacleCount)) return false;
    for (int j = 0; j < n; j++) {
      if (j == self) continue;
      if (radarRectsOverlap(r, radarIconRect(out[j].x, out[j].y, kRadarIconSizeLabeled))) {
        return false;
      }
      if (out[j].labeled && radarRectsOverlap(r, out[j].label)) return false;
    }
    return true;
  };

  // Tries the first side, then the other one.
  auto tryLabel = [&](int i, bool firstLeft) {
    RadarBlip& b = out[i];
    for (int attempt = 0; attempt < 2; attempt++) {
      const bool left = attempt == 0 ? firstLeft : !firstLeft;
      const RadarRect r =
          radarCallsignRectSide(b.x, b.y, labelWidths[b.index], labelHeight, left);
      if (!isFree(r, i)) continue;
      b.labeled = true;
      b.labelLeft = left;
      b.label = r;
      if (!smallIcons) b.iconSize = kRadarIconSizeLabeled;
      return true;
    }
    return false;
  };

  int labels = 0;
  // 1. Callsigns from the previous update stay where they were if they can.
  for (int i = 0; i < n && labels < maxLabels && hints != nullptr; i++) {
    const signed char hint = hints[out[i].index];
    if (hint == kRadarNoHint || list[out[i].index].callsign[0] == '\0') continue;
    if (tryLabel(i, hint == kRadarHintLeft)) labels++;
  }
  // 2. The remaining places go to the nearest aircraft.
  for (int i = 0; i < n && labels < maxLabels; i++) {
    if (out[i].labeled || list[out[i].index].callsign[0] == '\0') continue;
    if (tryLabel(i, out[i].x >= kRadarCallsignFlipX)) labels++;
  }
  return n;
}

// ---- Few redraws (issue #173: the board has little bandwidth to PSRAM) ----

// Which callsign label shows which aircraft. `slotIcao[k]` is the ICAO
// address label k showed in the previous update ("" when it was hidden),
// `wanted[j]` the address of the j-th aircraft that gets a callsign now. A
// callsign keeps the label it had, so only labels whose text, place or
// visibility really change are redrawn; new callsigns get a free label.
// Writes the label for wanted[j] into `slotOf[j]`, or -1 when there are more
// wanted than labels. At most kRadarMaxLabels labels.
inline void radarAssignLabelSlots(const char* const* slotIcao, int slotCount,
                                  const char* const* wanted, int wantedCount, int* slotOf) {
  bool used[kRadarMaxLabels] = {};
  if (slotCount > kRadarMaxLabels) slotCount = kRadarMaxLabels;
  for (int j = 0; j < wantedCount; j++) {
    slotOf[j] = -1;
    if (wanted[j][0] == '\0') continue;
    for (int k = 0; k < slotCount; k++) {
      if (!used[k] && strcmp(slotIcao[k], wanted[j]) == 0) {
        slotOf[j] = k;
        used[k] = true;
        break;
      }
    }
  }
  for (int j = 0; j < wantedCount; j++) {
    if (slotOf[j] >= 0) continue;
    for (int k = 0; k < slotCount; k++) {
      if (!used[k]) {
        slotOf[j] = k;
        used[k] = true;
        break;
      }
    }
  }
}
