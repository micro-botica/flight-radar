#pragma once

// Altitude bands of the aircraft colors (style guide, "Hoogteschaal"). Pure
// logic without LVGL, so the radar, list and detail card share one rule and
// it can be tested on a PC. theme::aircraftColor() turns a band into a color.

#include <math.h>

#include "model/aircraft.h"

constexpr int kAltitudeBandCount = 5;

// Maps an altitude in meters to the 0 to 4 index of the altitude colors:
// below 1 km, 1 to 3 km, 3 to 6 km, 6 to 9 km, above 9 km.
constexpr int altitudeBandMeters(int altitudeMeters) {
  return altitudeMeters < 1000 ? 0
         : altitudeMeters < 3000 ? 1
         : altitudeMeters < 6000 ? 2
         : altitudeMeters < 9000 ? 3
                                 : 4;
}

// Altitude of an aircraft in meters (the data is in feet). On the ground: 0.
inline int aircraftAltitudeMeters(const Aircraft& a) {
  if (a.onGround) return 0;
  return static_cast<int>(lroundf(static_cast<float>(a.altitudeFt) * 0.3048f));
}

inline int aircraftAltitudeBand(const Aircraft& a) {
  return altitudeBandMeters(aircraftAltitudeMeters(a));
}
