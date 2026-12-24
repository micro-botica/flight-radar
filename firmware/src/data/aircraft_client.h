#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "data/aircraft_fetch_core.h"
#include "data/aircraft_parser.h"
#include "data/fetch_health.h"

// Fetches the aircraft around the active location from adsb.fi every 10 s
// (aircraftfetch::kIntervalMs). After a failure it tries again after 10 s,
// 30 s, 60 s and then every 2 minutes (style guide version 6); on HTTP 429,
// or when a server reports a used-up quota in x-ratelimit-* headers (adsb.lol
// does, adsb.fi sends none), it waits for Retry-After or the quota reset, and
// 2 minutes without either (issue #14).
//
// The HTTPS request blocks until the answer is in (at most
// fetchbudget::kAttemptMs, see HttpsGet), so it runs in its own
// FreeRTOS task and the UI loop never waits for it. The loop tells the client
// where to look with setTarget() and picks up new lists with takeList().
class AircraftClient {
 public:
  // Reserves memory for the lists and starts the fetch task. Call once from
  // setup(). Without memory nothing is fetched and status() reports ServerError.
  void begin();

  // Call from loop(). The client only fetches while Wi-Fi is up and the
  // active profile has coordinates. A new location or range triggers a
  // fetch right away. A list for the previous location or range that was not
  // taken yet, or that was still being fetched, is dropped.
  void setTarget(bool wifiConnected, bool hasLocation, float lat, float lon, int rangeKm);

  // Copies the newest list into `out` and returns true when a fetch finished
  // since the last call; returns false otherwise (out is left alone).
  bool takeList(AircraftList& out);

  // "Opnieuw" on the radar (#14): try again as soon as the server allows
  // (aircraftfetch::kMinGapMs after the previous request), not while rate
  // limited.
  void retryNow();

  // While paused no new request starts (a firmware update is coming in, #25).
  // A request that is running finishes.
  void setPaused(bool paused);

  // What the client is doing, for "Geen gegevens" on the radar (#14): the
  // state of the last attempt, the time until the next try and the quota of
  // the last answer (-1 when not reported).
  struct Status {
    fetchhealth::State state = fetchhealth::State::Idle;
    uint32_t retryInMs = 0;
    long quotaLimit = -1;
    long quotaRemaining = -1;
    // How long the request that is running now takes so far, 0 when none
    // runs. Past fetchbudget::kAttemptMs (8 s) the screen can show "no
    // answer" without waiting for the request to return (issue #190).
    uint32_t fetchingForMs = 0;
    // An attempt runs now (also while it waits for its turn), or retryNow()
    // asked for one that has not started yet.
    bool attempting = false;
  };
  Status status();

 private:
  struct Target {
    bool active = false;
    bool wifi = false;
    float lat = 0.0f;
    float lon = 0.0f;
    int rangeKm = 0;
  };

  static void taskMain(void* self);
  void run();
  fetchhealth::State fetch(const Target& target, AircraftList& out, uint32_t& retryAfterMs,
                           fetchhealth::Quota& quota);
  void setState(fetchhealth::State state, uint32_t now);
  void leaveNoNetwork(uint32_t now);  // Call with lock_ held

  SemaphoreHandle_t lock_ = nullptr;
  Target target_;              // Written by loop(), read by the task
  // Both lists are used once per fetch and sit in PSRAM (#231). They are set in
  // begin() before the task starts and never change after that.
  AircraftList* ready_ = nullptr;  // Written by the task, read by loop(), under lock_
  bool hasNew_ = false;
  AircraftList* work_ = nullptr;   // Only used by the task
  aircraftfetch::Schedule schedule_;  // Changed under lock_
  fetchhealth::Health health_;        // Changed and read under lock_
  fetchhealth::Quota quota_;          // Written by the task, read under lock_
  bool fetching_ = false;             // Written by the task, read under lock_
  bool attempting_ = false;           // Written by the task, read under lock_
  bool retryRequested_ = false;       // Written by loop(), taken by the task, under lock_
  bool paused_ = false;               // Written by loop(), read by the task, under lock_
  uint32_t fetchStart_ = 0;           // Written by the task, read under lock_
};
