#pragma once

// Fake aircraft source (issue #13): plays back a recording of real adsb.lol
// data instead of fetching it, so the simulator, the browser preview and a
// board without network show realistic aircraft. Pure logic without Arduino.
//
// Each frame of the recording goes through the same parser as live data, so
// the UI gets exactly the same kind of AircraftList. After the last frame it
// starts again at the first (the aircraft then jump back once).
//
// Make a new recording with tools/record_aircraft.py.

#include <stdint.h>
#include <string.h>

#include "data/aircraft_parser.h"
#include "data/recording_zaandam.h"

class FakeAircraftSource {
 public:
  // Center of the recording. Use it as the home location, so the recorded
  // aircraft fall inside the radar.
  static constexpr float kLat = recording::kLat;
  static constexpr float kLon = recording::kLon;

  // Call often (from loop() or the simulator main loop). Returns true and
  // fills `out` with the next frame on the first call and then every
  // recording interval (10 s). Distance and bearing are derived from
  // (profileLat, profileLon), like the real source does.
  // When a frame cannot be parsed, update() returns false and failedFrame()
  // tells which frame it was, so the caller can log it.
  bool update(uint32_t nowMs, float profileLat, float profileLon, AircraftList& out) {
    failed_ = -1;
    if (started_ && nowMs - last_ < recording::kIntervalMs) return false;
    started_ = true;
    last_ = nowMs;
    const char* json = recording::kFrames[next_];
    frame_ = next_;
    next_ = (next_ + 1) % recording::kFrameCount;
    const bool ok = aircraftparser::parse(json, strlen(json), profileLat, profileLon, out) ==
                    aircraftparser::Result::Ok;
    if (!ok) failed_ = frame_;
    return ok;
  }

  // Index of the frame that was shown last (0 to kFrameCount - 1).
  int frame() const { return frame_; }

  // Index of the frame that could not be parsed in the last update() call,
  // or -1 when that call parsed its frame or had nothing to do.
  int failedFrame() const { return failed_; }

 private:
  bool started_ = false;
  uint32_t last_ = 0;
  int next_ = 0;
  int frame_ = 0;
  int failed_ = -1;
};
