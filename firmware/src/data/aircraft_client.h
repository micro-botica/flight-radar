#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "data/aircraft_fetch_core.h"
#include "data/aircraft_parser.h"

// Fetches the aircraft around the active location from adsb.lol every 10 s.
//
// The HTTPS request blocks for a second or more, so it runs in its own
// FreeRTOS task and the UI loop never waits for it. The loop tells the client
// where to look with setTarget() and picks up new lists with takeList().
class AircraftClient {
 public:
  // Starts the fetch task. Call once from setup().
  void begin();

  // Call from loop(). The client only fetches while Wi-Fi is up and the
  // active profile has coordinates. A new location or range triggers a
  // fetch right away. A list for the previous location that was not taken
  // yet, or that was still being fetched, is dropped.
  void setTarget(bool wifiConnected, bool hasLocation, float lat, float lon, int rangeKm);

  // Copies the newest list into `out` and returns true when a fetch finished
  // since the last call; returns false otherwise (out is left alone).
  bool takeList(AircraftList& out);

 private:
  struct Target {
    bool active = false;
    float lat = 0.0f;
    float lon = 0.0f;
    int rangeKm = 0;
  };

  static void taskMain(void* self);
  void run();
  bool fetch(const Target& target, AircraftList& out);

  SemaphoreHandle_t lock_ = nullptr;
  Target target_;              // Written by loop(), read by the task
  AircraftList ready_;         // Written by the task, read by loop()
  bool hasNew_ = false;
  AircraftList work_;          // Only used by the task
  aircraftfetch::Schedule schedule_;  // Only used by the task
};
