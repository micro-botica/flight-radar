#pragma once

#include <functional>

#include "data/weather_core.h"
#include "model/weather.h"

// Fetches the weather for the active location from Open-Meteo: right away
// for a new location, then every 15 minutes, with a slower retry after a
// failure. The last good weather stays available when a fetch fails.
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

 private:
  bool fetch(float lat, float lon);

  Weather weather_;
  weathercore::Schedule schedule_;
  ChangeCallback callback_;
};
