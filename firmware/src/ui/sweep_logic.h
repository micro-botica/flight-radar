#pragma once

// Pure math of the radar sweep (style guide, "Radarscherm"), free of LVGL so
// it can be tested on a PC. Angles are compass degrees: 0 is north (up),
// counting clockwise, the same as radarProject().

#include <math.h>
#include <stdint.h>

#include "radar_logic.h"

// Fans trailing the sweep line in the day: a wide faint one and a narrow
// brighter one, both starting at the line and reaching back.
constexpr int kSweepFanWideDeg = 30;
constexpr int kSweepFanWideOpaPercent = 7;
constexpr int kSweepFanNarrowDeg = 12;
constexpr int kSweepFanNarrowOpaPercent = 12;
constexpr int kSweepSecondsDay = 6;
constexpr int kSweepSecondsNight = 14;

// Time of one revolution in ms. At night the sweep turns slower.
constexpr uint32_t sweepPeriodMs(bool night) {
  return static_cast<uint32_t>(night ? kSweepSecondsNight : kSweepSecondsDay) * 1000u;
}

// How far behind the line the sweep draws something: the wide fan in the day,
// nothing (only the line) at night.
constexpr int sweepTrailDeg(bool night) { return night ? 0 : kSweepFanWideDeg; }

// Compass angle of the sweep line, 0 to 359, at `ms` milliseconds (any
// running clock, for example lv_tick_get()). Whole degrees, so the line and
// the fans (LVGL arcs take whole degrees) always line up. The clock may wrap
// around: only the position within the current revolution counts.
constexpr int sweepAngleDeg(uint32_t ms, uint32_t periodMs) {
  return periodMs == 0
             ? 0
             : static_cast<int>(static_cast<uint64_t>(ms % periodMs) * 360u / periodMs);
}

// Normalizes any angle in degrees to 0 to 359.
constexpr int sweepWrapDeg(int deg) { return ((deg % 360) + 360) % 360; }

// LVGL arcs count from east (3 o'clock), clockwise, because y points down.
constexpr int sweepLvglAngle(int compassDeg) { return sweepWrapDeg(compassDeg + 270); }

// An opacity percentage (0 to 100) as an LVGL opacity (0 to 255), rounded.
constexpr int sweepOpa(int percent) { return (percent * 255 + 50) / 100; }

// Point at `radius` from (cx, cy) in compass direction `deg`, rounded to
// whole pixels.
struct SweepPoint {
  int x;
  int y;
};
inline SweepPoint sweepPoint(int cx, int cy, int radius, int deg) {
  const float rad = static_cast<float>(sweepWrapDeg(deg)) * static_cast<float>(M_PI) / 180.0f;
  return {cx + static_cast<int>(lroundf(radius * sinf(rad))),
          cy - static_cast<int>(lroundf(radius * cosf(rad)))};
}

// Bounding box of the pie slice around (cx, cy) with `radius` that starts at
// compass angle `fromDeg` and runs clockwise over `spanDeg` degrees, grown by
// `pad` pixels on every side (line width and anti-aliasing). A span of 0 is
// just the line at `fromDeg`; 360 or more is the whole disc.
inline RadarRect sweepSliceBounds(int cx, int cy, int radius, int fromDeg, int spanDeg, int pad) {
  if (spanDeg >= 360) {
    return {cx - radius - pad, cy - radius - pad, cx + radius + pad, cy + radius + pad};
  }
  if (spanDeg < 0) spanDeg = 0;
  const int from = sweepWrapDeg(fromDeg);
  const SweepPoint a = sweepPoint(cx, cy, radius, from);
  const SweepPoint b = sweepPoint(cx, cy, radius, from + spanDeg);
  RadarRect r = {cx, cy, cx, cy};
  auto grow = [&r](int x, int y) {
    if (x < r.x1) r.x1 = x;
    if (x > r.x2) r.x2 = x;
    if (y < r.y1) r.y1 = y;
    if (y > r.y2) r.y2 = y;
  };
  grow(a.x, a.y);
  grow(b.x, b.y);
  // The arc bulges out to the full radius where it crosses north, east,
  // south or west.
  for (int axis = 0; axis < 360; axis += 90) {
    if (sweepWrapDeg(axis - from) <= spanDeg) {
      const SweepPoint p = sweepPoint(cx, cy, radius, axis);
      grow(p.x, p.y);
    }
  }
  r.x1 -= pad;
  r.y1 -= pad;
  r.x2 += pad;
  r.y2 += pad;
  return r;
}

// The screen area to redraw when the sweep line moves from `prevDeg` to
// `nextDeg` (clockwise) with `trailDeg` of fan behind it: the slice from the
// tail of the old fan to the new line covers both the old and the new
// drawing. When the sweep moved a long way (a stalled screen, or the first
// frame) this becomes the whole disc.
inline RadarRect sweepDirtyArea(int cx, int cy, int radius, int prevDeg, int nextDeg,
                                int trailDeg, int pad) {
  const int moved = sweepWrapDeg(nextDeg - prevDeg);
  return sweepSliceBounds(cx, cy, radius, prevDeg - trailDeg, trailDeg + moved, pad);
}
