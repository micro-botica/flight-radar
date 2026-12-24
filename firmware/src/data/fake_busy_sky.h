#pragma once

// Busy sky (issue #81): a made-up crowd of flying aircraft around a place, to
// check that the radar stays readable when it is busy. The recording in
// fake_aircraft_source.h has only about 10 flying aircraft; this gives
// kBusySkyCount, all inside the default 40 km range at any moment. Used by
// the "Busy sky" button of the browser preview, the native tests and the
// board build waveshare_s3_lcd_21_busy. Pure logic without Arduino.
//
// Every aircraft flies a straight line through the range circle at its own
// speed. When it reaches the edge it comes back in on the other side, so the
// sky stays equally busy. The same time always gives the same picture.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "data/aircraft_motion.h"
#include "data/aircraft_parser.h"

constexpr int kBusySkyCount = 28;
constexpr float kBusySkyRadiusKm = 38.0f;  // Just inside the 40 km range
constexpr uint32_t kBusySkyIntervalMs = 1000;  // New positions once per second

// Fills `out` with the busy sky around (lat, lon) `seconds` after the start,
// nearest first like the parser delivers it.
inline void fakeBusySky(float lat, float lon, float seconds, AircraftList& out) {
  static const char* const kAirlines[] = {"KLM", "TRA", "EZY", "RYR", "DLH",
                                          "BAW", "AFR", "SAS", "TFL", "CND"};
  constexpr int kAirlineCount = sizeof(kAirlines) / sizeof(kAirlines[0]);
  const float cosLat = cosf(lat * static_cast<float>(M_PI) / 180.0f);
  const int count = kBusySkyCount < static_cast<int>(kMaxAircraft)
                        ? kBusySkyCount
                        : static_cast<int>(kMaxAircraft);
  for (int i = 0; i < count; i++) {
    Aircraft& a = out.items[i];
    memset(&a, 0, sizeof(a));
    snprintf(a.icao, sizeof(a.icao), "%06X", 0x484000 + i);
    // Every fifth aircraft has no callsign, as in real data.
    if (i % 5 != 4) {
      snprintf(a.callsign, sizeof(a.callsign), "%s%d", kAirlines[i % kAirlineCount],
               100 + (i * 337) % 900);
    }
    a.trackDeg = static_cast<int16_t>((i * 137) % 360);
    a.groundSpeedKt = static_cast<int16_t>(180 + (i * 41) % 300);
    a.altitudeFt = 1500 + (i * 1733) % 37000;
    a.verticalRateFpm = static_cast<int16_t>(i % 3 == 0 ? 0 : (i % 3 == 1 ? 1200 : -900));
    a.hasPosition = true;
    a.onGround = false;

    // The line: `offset` km beside the center, `half` km from the center of
    // the line to the edge of the circle.
    const float offset = static_cast<float>((i * 37) % 67 - 33);
    const float half = sqrtf(kBusySkyRadiusKm * kBusySkyRadiusKm - offset * offset);
    const float km = static_cast<float>(a.groundSpeedKt) * kKmPerNauticalMile * seconds / 3600.0f;
    const float start = 2.0f * half * static_cast<float>((i * 71) % 100) / 100.0f;
    const float along = fmodf(start + km, 2.0f * half) - half;
    const float track = static_cast<float>(a.trackDeg) * static_cast<float>(M_PI) / 180.0f;
    const float east = along * sinf(track) + offset * cosf(track);
    const float north = along * cosf(track) - offset * sinf(track);
    a.lat = lat + north / kKmPerDegreeLat;
    a.lon = lon + east / (kKmPerDegreeLat * cosLat);
    aircraftDerive(a, lat, lon);
  }
  out.count = static_cast<size_t>(count);
  out.total = static_cast<size_t>(count);
  aircraftSortByDistance(out.items, out.count);
}
