#pragma once

// Turns the readsb style JSON of adsb.lol and adsb.fi into a list of Aircraft
// (see docs/decisions.md). Pure logic without Arduino, so it runs on a PC.
//
// adsb.lol calls the list "ac", adsb.fi calls it "aircraft"; both are
// accepted. Fields that are missing stay empty or zero.

#include <stddef.h>
#include <stdint.h>

#include "model/aircraft.h"

// Most aircraft kept in the list. When the answer has more, the nearest ones
// are kept: those are the ones the radar shows.
constexpr size_t kMaxAircraft = 64;

// The list the UI reads, nearest aircraft first. Aircraft without a position
// come last (they cannot be placed on the radar, but the list can show them).
struct AircraftList {
  Aircraft items[kMaxAircraft];
  size_t count = 0;
  size_t total = 0;  // Aircraft in the answer, also those that did not fit
};

namespace aircraftparser {

enum class Result {
  Ok,       // List filled (it may be empty: no aircraft in range)
  BadJson,  // Not valid JSON, or out of memory
  NoList,   // Valid JSON, but without an "ac" or "aircraft" list
};

// Parses `json` (length bytes) and fills `out`, deriving distance and
// bearing relative to the profile location (profileLat, profileLon).
// On an error `out` is left empty. Uses only memory that is freed again
// before it returns.
Result parse(const char* json, size_t length, float profileLat, float profileLon,
             AircraftList& out);

}  // namespace aircraftparser
