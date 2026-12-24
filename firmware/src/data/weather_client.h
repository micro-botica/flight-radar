#pragma once

#include <functional>

#include "data/weather_core.h"
#include "model/weather.h"

class BackgroundFetcher;

// Fetches the weather for the active location from Open-Meteo: right away
// for a new location, then every 15 minutes, with an exponential backoff
// after a failure (issue #14) and one early attempt when the aircraft work
// again after a failure (issue #236). The last good weather stays available when a
// fetch fails, for at most weathercore::kStaleMs; then it is cleared.
//
// The request itself runs in the background task (issue #190): update()
// only decides when to ask and applies the answer when it is in, so it
// never waits for the network.
class WeatherClient {
 public:
  using ChangeCallback = std::function<void(const Weather& weather)>;

  explicit WeatherClient(BackgroundFetcher& fetcher) : fetcher_(fetcher) {}

  // Call from loop(). hasLocation is false while the active profile has no
  // coordinates yet. `aircraft` is the state of the aircraft fetch
  // (AircraftClient::status()). Returns at once.
  void update(bool wifiConnected, bool hasLocation, float lat, float lon,
              fetchhealth::State aircraft);

  // Last successfully fetched weather (valid == false before the first one).
  const Weather& weather() const { return weather_; }

  // Called after each successful fetch, for the weather screen.
  void onChange(ChangeCallback callback) { callback_ = callback; }

  // State of the last attempt (ok, no network, rate limited, ...), and the
  // time until the next try, for a future status message.
  fetchhealth::State state() const { return health_.state(); }
  uint32_t retryInMs(uint32_t now) const { return schedule_.retryInMs(now); }

 private:
  void setState(fetchhealth::State state, uint32_t now);
  void applyResult(float lat, float lon);

  BackgroundFetcher& fetcher_;
  Weather weather_;
  float weatherLat_ = 0.0f;  // The place weather_ belongs to
  float weatherLon_ = 0.0f;
  fetchhealth::Health health_;
  weathercore::Schedule schedule_;
  ChangeCallback callback_;
};

// One request to Open-Meteo. Runs in the background task and takes at most
// fetchbudget::kAttemptMs. On Ok `out` holds the new weather; otherwise it
// is left alone. `retryAfterMs` is set on a 429 with a Retry-After header.
fetchhealth::State fetchWeather(float lat, float lon, Weather& out, uint32_t& retryAfterMs);
