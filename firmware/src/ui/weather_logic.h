#pragma once

// Pure logic of the weather screen, free of LVGL so it can be tested on a PC:
// the data the screen shows and the texts for temperature, wind, rain chance
// and hour.

#include <math.h>
#include <stdio.h>

#include "../model/weather.h"

// Everything the weather screen shows. Filled by main.cpp on the board and by
// the simulator with mock data.
struct WeatherScreenData {
  const char* profileName = "";  // active location profile, "" hides the title
  Weather weather;               // weather.valid is false until the first fetch
};

namespace weatherlogic {

// Temperature rounded to whole degrees: "9°", "-3°". A tiny negative value
// that rounds to zero shows "0°", never "-0°". Unknown: "--°".
inline void formatTemperature(float celsius, bool known, char* out, size_t size) {
  if (!known) {
    snprintf(out, size, "--\xC2\xB0");
    return;
  }
  int value = static_cast<int>(lroundf(celsius));
  if (value == 0) value = 0;
  snprintf(out, size, "%d\xC2\xB0", value);
}

// Wind as Dutch compass point and Beaufort force: "ZW 4 Bft". Unknown: "--".
inline void formatWind(const Weather& weather, char* out, size_t size) {
  if (!weather.valid) {
    snprintf(out, size, "--");
    return;
  }
  snprintf(out, size, "%s %d Bft", weather::windDirectionText(weather.windDirectionDeg),
           weather::beaufort(weather.windSpeedMs));
}

// Chance of rain in percent: "30%". Unknown (-1 or invalid): "--".
inline void formatChance(int percent, char* out, size_t size) {
  if (percent < 0) {
    snprintf(out, size, "--");
    return;
  }
  snprintf(out, size, "%d%%", percent > 100 ? 100 : percent);
}

// Hour of the forecast: "15:00".
inline void formatHour(int hour, char* out, size_t size) {
  snprintf(out, size, "%d:00", hour < 0 ? 0 : hour % 24);
}

// Description under the big temperature. While there is no weather yet the
// screen says so.
inline const char* description(const Weather& weather) {
  return weather.valid ? weather::description(weather.weatherCode) : "Weer wordt opgehaald";
}

}  // namespace weatherlogic
