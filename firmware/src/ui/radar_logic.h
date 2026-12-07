#pragma once

// Pure radar rules, free of LVGL so they can be tested on a PC.

#include <math.h>
#include <stdio.h>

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
  RadarRect label;  // Screen area of the callsign, when labeled
};

// Area of a callsign `width` x `height` px next to an icon at (x, y):
// 16 px right of the center, or 16 px left of it (right aligned) when the
// icon sits at x = 320 or further right. Vertically centered on the icon.
constexpr RadarRect radarCallsignRect(int x, int y, int width, int height) {
  return x >= kRadarCallsignFlipX
             ? RadarRect{x - kRadarCallsignOffsetX - width + 1, y - height / 2,
                         x - kRadarCallsignOffsetX, y - height / 2 + height - 1}
             : RadarRect{x + kRadarCallsignOffsetX, y - height / 2,
                         x + kRadarCallsignOffsetX + width - 1, y - height / 2 + height - 1};
}

constexpr RadarRect radarIconRect(int x, int y, int size) {
  return {x - size / 2, y - size / 2, x - size / 2 + size - 1, y - size / 2 + size - 1};
}

// Decides where every aircraft goes and which ones show their callsign.
//
// `list` must be sorted nearest first (aircraftparser::parse() does that).
// Aircraft outside the range, without a position or on the ground are left
// out (radarShowsAircraft()). Callsigns go to the nearest aircraft first, at
// most `maxLabels`. A callsign that would touch an obstacle (the ring
// labels), an earlier callsign or another icon is skipped, and the free
// place goes to the next aircraft with a callsign, so the radar shows as many
// as possible. Only labeled aircraft get the bigger icon (unless
// `smallIcons`, used at night). `labelWidths[i]` is the text width of the
// callsign of list[i] in px, `labelHeight` the line height of the font.
//
// Writes at most `maxOut` blips into `out` and returns how many.
inline int radarPlaceAircraft(const Aircraft* list, int count, int rangeKm, int maxLabels,
                              bool smallIcons, const int* labelWidths, int labelHeight,
                              const RadarRect* obstacles, int obstacleCount, RadarBlip* out,
                              int maxOut) {
  int n = 0;
  for (int i = 0; i < count && n < maxOut; i++) {
    if (!radarShowsAircraft(list[i], rangeKm)) continue;
    const RadarPoint p = radarProject(list[i], rangeKm);
    RadarBlip& b = out[n++];
    b.index = i;
    b.x = p.x;
    b.y = p.y;
    b.labeled = false;
    b.iconSize = kRadarIconSize;
    b.label = radarCallsignRect(b.x, b.y, labelWidths[i], labelHeight);
  }

  // Callsigns in order of distance: a nearer aircraft gets one first. Other
  // icons count at their largest size, so an icon that grows when it gets
  // its own callsign later never ends up under an earlier callsign.
  int labels = 0;
  for (int i = 0; i < n && labels < maxLabels; i++) {
    RadarBlip& b = out[i];
    if (list[b.index].callsign[0] == '\0') continue;
    bool blocked = radarCallsignBlocked(b.label, obstacles, obstacleCount);
    for (int j = 0; j < n && !blocked; j++) {
      if (j == i) continue;
      if (radarRectsOverlap(b.label, radarIconRect(out[j].x, out[j].y, kRadarIconSizeLabeled))) {
        blocked = true;
      }
      if (out[j].labeled && radarRectsOverlap(b.label, out[j].label)) blocked = true;
    }
    if (blocked) continue;
    b.labeled = true;
    if (!smallIcons) b.iconSize = kRadarIconSizeLabeled;
    labels++;
  }
  return n;
}
