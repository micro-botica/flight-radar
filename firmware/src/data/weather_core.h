#pragma once

// Pure logic of the weather fetch (no hardware, runs on a PC): the Open-Meteo
// request, reading its JSON answer and deciding when to fetch again.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <string>

#include "data/fetch_health.h"
#include "model/weather.h"

namespace weathercore {

constexpr const char* kHost = "api.open-meteo.com";
constexpr uint32_t kIntervalMs = 15UL * 60UL * 1000UL;  // normal refresh
constexpr uint32_t kRetryMinMs = 60UL * 1000UL;         // first retry after a failure
constexpr uint32_t kMinGapMs = 2UL * 1000UL;            // never two requests closer together
// The weather on screen is kept this long after the last good fetch; after
// that it is cleared and the screen shows its "no weather yet" texts.
constexpr uint32_t kStaleMs = 2UL * 60UL * 60UL * 1000UL;

// Request path for a location. Asks only for the fields the weather screen
// needs: the current hour plus the next kWeatherForecastHours hours.
inline std::string requestPath(float lat, float lon) {
  char buf[320];
  snprintf(buf, sizeof(buf),
           "/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code,wind_speed_10m,wind_direction_10m,is_day"
           "&hourly=temperature_2m,weather_code,precipitation_probability"
           "&forecast_hours=%d&timezone=Europe%%2FAmsterdam&wind_speed_unit=ms",
           lat, lon, kWeatherForecastHours + 1);
  return buf;
}

enum class Result { Ok, BadResponse };

namespace detail {

// Text of the object `"name":{...}`, without the braces, or "" when missing.
// The objects in the answer contain no nested objects.
inline std::string object(const std::string& json, const char* name) {
  const std::string key = std::string("\"") + name + "\":{";
  const size_t start = json.find(key);
  if (start == std::string::npos) return "";
  const size_t open = start + key.size();
  const size_t close = json.find('}', open);
  if (close == std::string::npos) return "";
  return json.substr(open, close - open);
}

// Number after `"name":` in `section`. Returns false when it is missing or
// null.
inline bool number(const std::string& section, const char* name, double& out) {
  const std::string key = std::string("\"") + name + "\":";
  const size_t pos = section.find(key);
  if (pos == std::string::npos) return false;
  const char* start = section.c_str() + pos + key.size();
  char* end = nullptr;
  out = strtod(start, &end);
  return end != start;
}

// The array after `"name":[` in `section`, without the brackets.
inline std::string array(const std::string& section, const char* name) {
  const std::string key = std::string("\"") + name + "\":[";
  const size_t pos = section.find(key);
  if (pos == std::string::npos) return "";
  const size_t open = pos + key.size();
  const size_t close = section.find(']', open);
  if (close == std::string::npos) return "";
  return section.substr(open, close - open);
}

// Element `index` of a comma separated array. Returns false for null or when
// the array is too short.
inline bool element(const std::string& items, int index, double& out) {
  size_t pos = 0;
  for (int i = 0; i < index; i++) {
    pos = items.find(',', pos);
    if (pos == std::string::npos) return false;
    pos++;
  }
  const char* start = items.c_str() + pos;
  char* end = nullptr;
  out = strtod(start, &end);
  return end != start;
}

// Hour and minute from an ISO time "2026-12-07T21:30" (with or without quotes).
inline bool timeOfDay(const std::string& text, int& hour, int& minute) {
  const size_t t = text.find('T');
  if (t == std::string::npos || t + 5 >= text.size() || text[t + 3] != ':') return false;
  hour = atoi(text.c_str() + t + 1);
  minute = atoi(text.c_str() + t + 4);
  return hour >= 0 && hour < 24 && minute >= 0 && minute < 60;
}

// Element `index` of an array of quoted strings, without the quotes.
inline std::string stringElement(const std::string& items, int index) {
  size_t pos = 0;
  for (int i = 0; i < index; i++) {
    pos = items.find(',', pos);
    if (pos == std::string::npos) return "";
    pos++;
  }
  const size_t end = items.find(',', pos);
  return items.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
}

}  // namespace detail

// Reads an Open-Meteo answer for requestPath(). The first hourly entry is the
// current hour: it gives the current chance of rain. The next four entries are
// the forecast. On BadResponse `out` is left unchanged.
inline Result parseResponse(const std::string& json, Weather& out) {
  using namespace detail;
  const std::string current = object(json, "current");
  const std::string hourly = object(json, "hourly");
  if (current.empty() || hourly.empty()) return Result::BadResponse;

  Weather w;
  double v = 0;
  const size_t timePos = current.find("\"time\":");
  if (timePos == std::string::npos ||
      !timeOfDay(current.substr(timePos, 30), w.updatedHour, w.updatedMinute)) {
    return Result::BadResponse;
  }
  if (!number(current, "temperature_2m", v)) return Result::BadResponse;
  w.temperatureC = static_cast<float>(v);
  if (!number(current, "weather_code", v)) return Result::BadResponse;
  w.weatherCode = static_cast<int>(v);
  if (!number(current, "wind_speed_10m", v)) return Result::BadResponse;
  w.windSpeedMs = static_cast<float>(v);
  if (!number(current, "wind_direction_10m", v)) return Result::BadResponse;
  w.windDirectionDeg = static_cast<int>(lround(v));
  w.isDay = !number(current, "is_day", v) || v != 0;

  const std::string times = array(hourly, "time");
  const std::string temps = array(hourly, "temperature_2m");
  const std::string codes = array(hourly, "weather_code");
  const std::string chances = array(hourly, "precipitation_probability");
  if (times.empty() || temps.empty() || codes.empty()) return Result::BadResponse;
  if (element(chances, 0, v)) w.precipitationChance = static_cast<int>(lround(v));

  for (int i = 0; i < kWeatherForecastHours; i++) {
    WeatherHour& h = w.hours[i];
    int minute = 0;
    if (!timeOfDay(stringElement(times, i + 1), h.hour, minute)) return Result::BadResponse;
    if (!element(temps, i + 1, v)) return Result::BadResponse;
    h.temperatureC = static_cast<float>(v);
    if (!element(codes, i + 1, v)) return Result::BadResponse;
    h.weatherCode = static_cast<int>(v);
    if (element(chances, i + 1, v)) h.precipitationChance = static_cast<int>(lround(v));
  }

  w.valid = true;
  out = w;
  return Result::Ok;
}

// When to fetch: every kIntervalMs; after a failure an exponential backoff
// from kRetryMinMs up to kIntervalMs (with jitter, and honouring Retry-After
// on a 429); at once for a new location, but never two requests within
// kMinGapMs and never while rate limited.
constexpr fetchhealth::Policy kPolicy = {kIntervalMs, kRetryMinMs, kIntervalMs, kMinGapMs};

// About 1 km: smaller changes are rounding of the same postcode. Also used to
// drop an answer that arrives after the location changed (issue #190).
inline bool samePlace(float latA, float lonA, float latB, float lonB) {
  return fabsf(latA - latB) <= 0.01f && fabsf(lonA - lonB) <= 0.01f;
}

class Schedule {
 public:
  bool due(uint32_t now, float lat, float lon) const {
    return schedule_.due(now, started_ && movedFrom(lat, lon));
  }

  void fetched(uint32_t now, float lat, float lon, fetchhealth::State result,
               uint32_t waitHintMs = 0, uint32_t random = 0) {
    started_ = true;
    lat_ = lat;
    lon_ = lon;
    schedule_.fetched(now, result, waitHintMs, random);
  }

  uint32_t waitMs() const { return schedule_.waitMs(); }
  uint32_t retryInMs(uint32_t now) const { return schedule_.retryInMs(now); }

 private:
  bool movedFrom(float lat, float lon) const { return !samePlace(lat, lon, lat_, lon_); }

  fetchhealth::Schedule schedule_{kPolicy};
  bool started_ = false;
  float lat_ = 0.0f;
  float lon_ = 0.0f;
};

}  // namespace weathercore
