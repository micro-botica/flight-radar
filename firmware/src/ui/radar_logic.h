#pragma once

// Pure radar rules, free of LVGL so they can be tested on a PC.

#include <stdio.h>

constexpr int kRadarRingCount = 4;
constexpr int kRadarDefaultRangeKm = 40;

// Distance in km of ring 0 to 3 at the given range. The outer ring is the
// range itself, the others are a quarter, half and three quarters of it.
constexpr int radarRingKm(int rangeKm, int ring) {
  return rangeKm * (ring + 1) / kRadarRingCount;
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
