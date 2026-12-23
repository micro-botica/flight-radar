#pragma once

// Moving aircraft between two data updates (dead reckoning): from the last
// known position, along the track at the ground speed. Pure logic without
// Arduino, used by the browser preview (#127) to make the aircraft fly
// between updates.

#include <math.h>
#include <stddef.h>

#include "model/aircraft.h"

constexpr float kKmPerDegreeLat = 111.32f;
constexpr float kKmPerNauticalMile = 1.852f;

// Moves `a` `seconds` ahead along its track at its ground speed. Aircraft
// without a position or without speed stay where they are. The altitude is
// kept. Call aircraftDerive() afterwards for the new distance and bearing.
// A flat earth is fine here: an airliner covers a few km per update.
inline void aircraftAdvance(Aircraft& a, float seconds) {
  if (!a.hasPosition || a.groundSpeedKt <= 0 || !(seconds > 0.0f)) return;
  const float km = static_cast<float>(a.groundSpeedKt) * kKmPerNauticalMile * seconds / 3600.0f;
  const float track = static_cast<float>(a.trackDeg) * static_cast<float>(M_PI) / 180.0f;
  const float cosLat = cosf(a.lat * static_cast<float>(M_PI) / 180.0f);
  a.lat += km * cosf(track) / kKmPerDegreeLat;
  if (cosLat > 0.01f) a.lon += km * sinf(track) / (kKmPerDegreeLat * cosLat);
}

// Sorts nearest first, aircraft without a position last, as the parser
// delivers them. Needed again after moving, because the radar labels the
// nearest aircraft. Insertion sort: short lists, no extra memory.
inline void aircraftSortByDistance(Aircraft* list, size_t count) {
  auto key = [](const Aircraft& a) { return a.hasPosition ? a.distanceKm : INFINITY; };
  for (size_t i = 1; i < count; i++) {
    const Aircraft item = list[i];
    size_t j = i;
    while (j > 0 && key(list[j - 1]) > key(item)) {
      list[j] = list[j - 1];
      j--;
    }
    list[j] = item;
  }
}
