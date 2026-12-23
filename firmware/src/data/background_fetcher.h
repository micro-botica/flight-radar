#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "data/background_jobs.h"
#include "data/fetch_health.h"
#include "data/geocoder_core.h"
#include "model/weather.h"

// Runs the postcode lookup, the IP location and the weather fetch in one
// FreeRTOS task on core 0 (issue #190), so the UI loop on core 1 never waits
// for the network. The aircraft have their own task (AircraftClient).
//
// The loop decides when to fetch (backoff, schedules) and asks with
// request*(); the task runs the jobs one after the other; the loop picks the
// results up with take*() and applies them. All data passes through copies
// under a lock, so the screens are only changed from the loop.
class BackgroundFetcher {
 public:
  struct PostcodeResult {
    int profileIndex = -1;
    char postcode[16] = {};  // "1234 AB" fits easily
    geocoder::Result result = geocoder::Result::BadResponse;
    float lat = 0.0f;
    float lon = 0.0f;
  };

  struct IpResult {
    bool ok = false;
    float lat = 0.0f;
    float lon = 0.0f;
  };

  struct WeatherResult {
    float lat = 0.0f;  // Where the weather was asked for
    float lon = 0.0f;
    fetchhealth::State state = fetchhealth::State::Idle;
    uint32_t retryAfterMs = 0;
    Weather weather;  // Valid when state is Ok
  };

  // Starts the task. Call once from setup().
  void begin();

  // Loop: ask for a job. False while the same kind is still waiting, running
  // or has a result that was not taken (then nothing changes).
  bool requestPostcode(int profileIndex, const char* postcode);
  bool requestIpLocation();
  bool requestWeather(float lat, float lon);

  // Loop: true from the request until the result is taken.
  bool busy(bgjobs::Kind kind);

  // Loop: true once per finished job, with its result.
  bool takePostcode(PostcodeResult& out);
  bool takeIpLocation(IpResult& out);
  bool takeWeather(WeatherResult& out);

 private:
  static void taskMain(void* self);
  void run();
  bool request(bgjobs::Kind kind);
  bool take(bgjobs::Kind kind);

  SemaphoreHandle_t lock_ = nullptr;
  bgjobs::Board board_;  // Under lock_
  // Requests and results, under lock_. The task copies a request out before
  // it fetches and writes the result back afterwards.
  PostcodeResult postcode_;
  IpResult ip_;
  WeatherResult weather_;
};
