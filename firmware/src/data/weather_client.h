#pragma once

#include <functional>

#include "data/weather_core.h"
#include "model/weather.h"

// Fetches the weather for the active location from Open-Meteo: right away
// for a new location, then every 15 minutes, with an exponential backoff
// after a failure (issue #14). The last good weather stays available when a
// fetch fails, for at most weathercore::kStaleMs; then it is cleared.
class WeatherClient {
 public:
  using ChangeCallback = std::function<void(const Weather& weather)>;

  // Call from loop(). hasLocation is false while the active profile has no
  // coordinates yet. A fetch blocks for up to a few seconds.
  void update(bool wifiConnected, bool hasLocation, float lat, float lon);

  // Last successfully fetched weather (valid == false before the first one).
  const Weather& weather() const { return weather_; }

  // Called after each successful fetch, for the weather screen.
  void onChange(ChangeCallback callback) { callback_ = callback; }

  // State of the last attempt (ok, no network, rate limited, ...), and the
  // time until the next try, for a future status message.
  fetchhealth::State state() const { return health_.state(); }
  uint32_t retryInMs(uint32_t now) const { return schedule_.retryInMs(now); }

 private:
  fetchhealth::State fetch(float lat, float lon, uint32_t& retryAfterMs);
  void setState(fetchhealth::State state, uint32_t now);

  Weather weather_;
  fetchhealth::Health health_;
  weathercore::Schedule schedule_;
  ChangeCallback callback_;
};
