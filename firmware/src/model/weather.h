#pragma once

// Weather for the active location: current conditions and a short hourly
// forecast. Plain data without Arduino types, so the weather screen and the
// simulator can use it. Filled from Open-Meteo (docs/decisions.md, decision 4).

#include <stdint.h>

constexpr int kWeatherForecastHours = 4;

// The four icons of the design (docs/design/schermen/weer.png). Snow and
// thunder have no icon of their own and use Rain; the description tells them
// apart.
enum class WeatherIcon { Sun, PartlyCloudy, Cloudy, Rain };

struct WeatherHour {
  int hour = 0;                  // local hour, 0..23
  float temperatureC = 0.0f;
  int weatherCode = 0;           // WMO code
  int precipitationChance = -1;  // percent, -1 when unknown
};

struct Weather {
  bool valid = false;            // false until the first successful fetch
  int updatedHour = 0;           // local time of the model values, 0..23
  int updatedMinute = 0;
  float temperatureC = 0.0f;
  int weatherCode = 0;           // WMO code
  float windSpeedMs = 0.0f;
  int windDirectionDeg = 0;      // where the wind comes from, 0 = north
  bool isDay = true;
  int precipitationChance = -1;  // percent for the current hour, -1 when unknown
  WeatherHour hours[kWeatherForecastHours];  // the next 4 whole hours
};

namespace weather {

// Wind force on the Beaufort scale (0..12) from the speed in m/s.
inline int beaufort(float speedMs) {
  // Upper bound of each force, in m/s.
  static constexpr float kLimits[12] = {0.3f,  1.6f,  3.4f,  5.5f,  8.0f,  10.8f,
                                        13.9f, 17.2f, 20.8f, 24.5f, 28.5f, 32.7f};
  for (int i = 0; i < 12; i++) {
    if (speedMs < kLimits[i]) return i;
  }
  return 12;
}

// Dutch compass point the wind comes from: N, NO, O, ZO, Z, ZW, W or NW.
inline const char* windDirectionText(int degrees) {
  static constexpr const char* kPoints[8] = {"N", "NO", "O", "ZO", "Z", "ZW", "W", "NW"};
  int d = degrees % 360;
  if (d < 0) d += 360;
  return kPoints[((d * 2 + 45) / 90) % 8];
}

inline WeatherIcon iconFor(int code) {
  if (code <= 1) return WeatherIcon::Sun;           // clear, mainly clear
  if (code == 2) return WeatherIcon::PartlyCloudy;  // partly cloudy
  if (code == 3 || code == 45 || code == 48) return WeatherIcon::Cloudy;  // overcast, fog
  return WeatherIcon::Rain;  // drizzle, rain, snow, showers, thunder
}

// Short Dutch description of a WMO weather code.
inline const char* description(int code) {
  switch (code) {
    case 0: return "Helder";
    case 1: return "Overwegend helder";
    case 2: return "Half bewolkt";
    case 3: return "Bewolkt";
    case 45:
    case 48: return "Mist";
    case 51:
    case 53:
    case 55: return "Motregen";
    case 56:
    case 57:
    case 66:
    case 67: return "IJzel";
    case 61:
    case 63: return "Regen";
    case 65: return "Zware regen";
    case 71:
    case 73:
    case 75:
    case 77: return "Sneeuw";
    case 80:
    case 81: return "Regenbuien";
    case 82: return "Zware buien";
    case 85:
    case 86: return "Sneeuwbuien";
    case 95: return "Onweer";
    case 96:
    case 99: return "Onweer met hagel";
    default: return "Onbekend";
  }
}

}  // namespace weather
