// Weather fetch and the weather screen.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/data/weather_core.h"
#include "../src/ui/weather_logic.h"
#include "test_check.h"

// Weather: Open-Meteo request, parsing, schedule and display helpers.
static void testWeather() {
  using namespace weathercore;
  const std::string path = requestPath(52.37f, 4.9f);
  CHECK(path.find("latitude=52.3700&longitude=4.9000") != std::string::npos);
  CHECK(path.find("forecast_hours=5") != std::string::npos);
  CHECK(path.find("timezone=Europe%2FAmsterdam") != std::string::npos);
  CHECK(path.find("wind_speed_unit=ms") != std::string::npos);

  // Real answer for Amsterdam, 7 December 2026.
  const char* ok =
      "{\"latitude\":52.366,\"longitude\":4.901,\"generationtime_ms\":0.18,"
      "\"utc_offset_seconds\":3600,\"timezone\":\"Europe/Amsterdam\","
      "\"timezone_abbreviation\":\"GMT+1\",\"elevation\":11.0,"
      "\"current_units\":{\"time\":\"iso8601\",\"interval\":\"seconds\","
      "\"temperature_2m\":\"\xC2\xB0" "C\",\"weather_code\":\"wmo code\","
      "\"wind_speed_10m\":\"m/s\",\"wind_direction_10m\":\"\xC2\xB0\",\"is_day\":\"\"},"
      "\"current\":{\"time\":\"2026-12-07T21:30\",\"interval\":900,"
      "\"temperature_2m\":6.5,\"weather_code\":3,\"wind_speed_10m\":3.00,"
      "\"wind_direction_10m\":220,\"is_day\":0},"
      "\"hourly_units\":{\"time\":\"iso8601\",\"temperature_2m\":\"\xC2\xB0" "C\","
      "\"weather_code\":\"wmo code\",\"precipitation_probability\":\"%\"},"
      "\"hourly\":{\"time\":[\"2026-12-07T21:00\",\"2026-12-07T22:00\","
      "\"2026-12-07T23:00\",\"2026-12-08T00:00\",\"2026-12-08T01:00\"],"
      "\"temperature_2m\":[6.4,6.5,6.2,6.2,6.3],\"weather_code\":[3,3,3,3,51],"
      "\"precipitation_probability\":[2,2,2,3,6]}}";
  Weather w;
  CHECK(parseResponse(ok, w) == Result::Ok);
  CHECK(w.valid);
  CHECK(w.updatedHour == 21 && w.updatedMinute == 30);
  CHECK(w.temperatureC > 6.4f && w.temperatureC < 6.6f);
  CHECK(w.weatherCode == 3);
  CHECK(w.windSpeedMs > 2.9f && w.windSpeedMs < 3.1f);
  CHECK(w.windDirectionDeg == 220);
  CHECK(!w.isDay);
  CHECK(w.precipitationChance == 2);
  CHECK(w.hours[0].hour == 22 && w.hours[1].hour == 23);
  CHECK(w.hours[2].hour == 0 && w.hours[3].hour == 1);
  CHECK(w.hours[3].weatherCode == 51 && w.hours[3].precipitationChance == 6);
  CHECK(w.hours[1].temperatureC > 6.1f && w.hours[1].temperatureC < 6.3f);

  // Unknown rain chance (null) is allowed, a missing forecast hour is not.
  std::string nulls = ok;
  nulls.replace(nulls.find("[2,2,2,3,6]"), 11, "[null,2,null,3,6]");
  Weather n;
  CHECK(parseResponse(nulls, n) == Result::Ok);
  CHECK(n.precipitationChance == -1 && n.hours[1].precipitationChance == -1);
  CHECK(n.hours[0].precipitationChance == 2);
  std::string shortList = ok;
  shortList.replace(shortList.find("[6.4,6.5,6.2,6.2,6.3]"), 21, "[6.4,6.5]");
  CHECK(parseResponse(shortList, n) == Result::BadResponse);

  // A bad answer leaves the last good weather untouched.
  CHECK(parseResponse("<html>error</html>", w) == Result::BadResponse);
  CHECK(parseResponse("{\"error\":true,\"reason\":\"x\"}", w) == Result::BadResponse);
  CHECK(w.valid && w.weatherCode == 3);

  CHECK(weather::beaufort(0.0f) == 0);
  CHECK(weather::beaufort(3.0f) == 2);
  CHECK(weather::beaufort(5.5f) == 4);
  CHECK(weather::beaufort(20.0f) == 8);
  CHECK(weather::beaufort(40.0f) == 12);
  CHECK(strcmp(weather::windDirectionText(0), "N") == 0);
  CHECK(strcmp(weather::windDirectionText(220), "ZW") == 0);
  CHECK(strcmp(weather::windDirectionText(337), "NW") == 0);
  CHECK(strcmp(weather::windDirectionText(338), "N") == 0);
  CHECK(strcmp(weather::windDirectionText(90), "O") == 0);
  CHECK(weather::iconFor(0) == WeatherIcon::Sun);
  CHECK(weather::iconFor(2) == WeatherIcon::PartlyCloudy);
  CHECK(weather::iconFor(45) == WeatherIcon::Cloudy);
  CHECK(weather::iconFor(61) == WeatherIcon::Rain);
  CHECK(weather::iconFor(95) == WeatherIcon::Rain);
  CHECK(strcmp(weather::description(3), "Bewolkt") == 0);
  CHECK(strcmp(weather::description(81), "Regenbuien") == 0);
  CHECK(strcmp(weather::description(42), "Onbekend") == 0);

  // Schedule: right away, then every 15 min; retries 10, 20, 40 s ... 15 min.
  using fetchhealth::State;
  Schedule s;
  CHECK(s.due(1000, 52.0f, 5.0f));
  s.fetched(1000, 52.0f, 5.0f, State::Ok);
  CHECK(!s.due(1000 + kIntervalMs - 1, 52.0f, 5.0f));
  CHECK(s.due(1000 + kIntervalMs, 52.0f, 5.0f));
  CHECK(s.due(1000 + kMinGapMs, 52.5f, 5.0f));  // new location: fetch now
  s.fetched(5000, 52.0f, 5.0f, State::Unreachable);
  CHECK(s.waitMs() == 10000);
  s.fetched(5000, 52.0f, 5.0f, State::ServerError);
  CHECK(s.waitMs() == 20000);
  for (uint32_t wait = 40000; wait < kIntervalMs; wait *= 2) {
    s.fetched(5000, 52.0f, 5.0f, State::Unreachable);
    CHECK(s.waitMs() == wait);
  }
  for (int i = 0; i < 3; i++) {
    s.fetched(5000, 52.0f, 5.0f, State::Unreachable);
    CHECK(s.waitMs() == kIntervalMs);
  }
  s.fetched(5000, 52.0f, 5.0f, State::Ok);
  s.fetched(5000, 52.0f, 5.0f, State::BadData);
  CHECK(s.waitMs() == 10000);  // retry delay starts over after a success
  // Jitter shortens a delay by at most a quarter.
  s.fetched(5000, 52.0f, 5.0f, State::BadData, 0, 3000);
  CHECK(s.waitMs() == 20000 - 3000);
  Schedule wrap;
  wrap.fetched(0xFFFFF000u, 52.0f, 5.0f, State::Ok);
  CHECK(!wrap.due(0x00001000u, 52.0f, 5.0f));  // millis() wrapped, 8 s later
}

// Early attempt when the aircraft work again after a failure (issue #236).
static void testWeatherEarlyAttempt() {
  using namespace weathercore;
  using fetchhealth::State;
  constexpr float kLat = 52.0f;
  constexpr float kLon = 5.0f;
  puts("weather: early attempt when the aircraft work again");

  // The whole sequence, also when millis() wraps at any point in it.
  const uint32_t starts[] = {1000u, 0xFFFFFFFFu, 0xFFFFFFFFu - 1000u, 0xFFFFFFFFu - 100000u,
                             0xFFFFFFFFu - 200000u};
  for (const uint32_t t : starts) {
    Schedule s;
    for (int i = 0; i < 6; i++) s.fetched(t, kLat, kLon, State::Unreachable);
    CHECK(s.waitMs() == 320000);
    CHECK(!s.aircraftState(t + 100, State::Ok));  // Never failed: no recovery
    CHECK(!s.aircraftState(t + 200, State::NoInternet));
    CHECK(!s.aircraftState(t + 300, State::Idle));  // Wi-Fi is back, no answer yet
    CHECK(s.aircraftState(t + 1000, State::Ok));
    CHECK(!s.aircraftState(t + 1100, State::Ok));  // Once per recovery
    CHECK(!s.due(t + kMinGapMs - 1, kLat, kLon));
    CHECK(s.due(t + kMinGapMs, kLat, kLon));

    // It fails: the backoff goes on, and a second recovery has to wait.
    s.fetched(t + 3000, kLat, kLon, State::Unreachable);
    CHECK(s.waitMs() == 640000);
    CHECK(!s.aircraftState(t + 4000, State::Unreachable));
    CHECK(!s.aircraftState(t + 5000, State::Ok));
    CHECK(!s.due(t + 1000 + kEarlyGapMs - 1, kLat, kLon));
    CHECK(!s.aircraftState(t + 1000 + kEarlyGapMs - 1, State::Ok));
    CHECK(s.aircraftState(t + 1000 + kEarlyGapMs, State::Ok));
    CHECK(s.due(t + 1000 + kEarlyGapMs, kLat, kLon));

    // It works: back to every 15 minutes, a recovery changes nothing.
    const uint32_t ok = t + 2000 + kEarlyGapMs;
    s.fetched(ok, kLat, kLon, State::Ok);
    s.aircraftState(ok + 1000, State::Unreachable);
    CHECK(!s.aircraftState(ok + 11000, State::Ok));
    CHECK(!s.due(ok + kIntervalMs - 1, kLat, kLon));
    CHECK(s.due(ok + kIntervalMs, kLat, kLon));

    // After good weather the next outage gets its early attempt at once.
    s.fetched(ok + 20000, kLat, kLon, State::Unreachable);
    s.aircraftState(ok + 21000, State::Unreachable);
    CHECK(s.aircraftState(ok + 22000, State::Ok));
  }

  // Aircraft that fail again while the early attempt waits: not tried.
  Schedule gone;
  gone.fetched(1000, kLat, kLon, State::Unreachable);
  gone.aircraftState(2000, State::Unreachable);
  CHECK(gone.aircraftState(3000, State::Ok));
  for (int i = 0; i < 7; i++) gone.fetched(4000, kLat, kLon, State::Unreachable);
  gone.aircraftState(5000, State::Unreachable);
  CHECK(!gone.aircraftState(6000, State::Ok));
  gone.aircraftState(7000, State::Unreachable);
  CHECK(!gone.aircraftState(3000 + kEarlyGapMs, State::Unreachable));
  CHECK(!gone.due(3000 + kEarlyGapMs, kLat, kLon));

  // A 429 of the weather service is never shortened, with or without
  // Retry-After, also not when the recovery was still waiting.
  Schedule limited;
  limited.fetched(1000, kLat, kLon, State::RateLimited);
  CHECK(limited.waitMs() == kRateLimitNoHintMs);
  limited.fetched(1000, kLat, kLon, State::RateLimited, 3600000);
  CHECK(limited.waitMs() == 3600000);
  for (uint32_t now = 2000; now < 1000 + 3600000; now += 10000) {
    limited.aircraftState(now, State::Unreachable);
    CHECK(!limited.aircraftState(now + 100, State::Ok));
    CHECK(!limited.due(now + 100, kLat, kLon));
  }
  CHECK(limited.due(1000 + 3600000, kLat, kLon));

  // Flapping aircraft for an hour while the weather keeps failing: never
  // more than one early attempt per kEarlyGapMs on top of the backoff.
  Schedule flap;
  int requests = 0;
  int early = 0;
  for (uint32_t now = 0; now < 3600000; now += 1000) {
    const bool failing = (now / 10000) % 2 == 0;
    if (flap.aircraftState(now, failing ? State::Unreachable : State::Ok)) early++;
    if (flap.due(now, kLat, kLon)) {
      requests++;
      flap.fetched(now, kLat, kLon, State::Unreachable);
    }
  }
  CHECK(early >= 20 && early <= 30);
  CHECK(requests <= early + 10);
}

// The last weather stays on screen for 2 hours without internet: failed
// attempts do not make it older or newer.
static void testWeatherKept() {
  using fetchhealth::State;
  puts("weather: kept for 2 hours without internet");
  const uint32_t starts[] = {1000u, 0xFFFFFFFFu - 3600000u};
  for (const uint32_t ok : starts) {
    fetchhealth::Health h;
    h.set(State::Ok, ok);
    for (uint32_t age = 60000; age < weathercore::kStaleMs; age += 60000) {
      h.set(age % 120000 == 0 ? State::Unreachable : State::NoNetwork, ok + age);
      CHECK(h.fresh(ok + age, weathercore::kStaleMs));
    }
    CHECK(h.fresh(ok + weathercore::kStaleMs - 1, weathercore::kStaleMs));
    CHECK(!h.fresh(ok + weathercore::kStaleMs, weathercore::kStaleMs));
  }
}

static void testWeatherLogic() {
  using namespace weatherlogic;
  char text[32];
  formatTemperature(9.4f, true, text, sizeof(text));
  CHECK(strcmp(text, "9\xC2\xB0") == 0);
  formatTemperature(8.6f, true, text, sizeof(text));
  CHECK(strcmp(text, "9\xC2\xB0") == 0);
  formatTemperature(-2.6f, true, text, sizeof(text));
  CHECK(strcmp(text, "-3\xC2\xB0") == 0);
  formatTemperature(-0.2f, true, text, sizeof(text));
  CHECK(strcmp(text, "0\xC2\xB0") == 0);
  formatTemperature(5.0f, false, text, sizeof(text));
  CHECK(strcmp(text, "--\xC2\xB0") == 0);

  Weather w;
  formatWind(w, text, sizeof(text));
  CHECK(strcmp(text, "--") == 0);
  CHECK(strcmp(description(w), "Weer wordt opgehaald") == 0);
  w.valid = true;
  w.windDirectionDeg = 225;
  w.windSpeedMs = 6.0f;
  w.weatherCode = 2;
  formatWind(w, text, sizeof(text));
  CHECK(strcmp(text, "ZW 4 Bft") == 0);
  CHECK(strcmp(description(w), "Half bewolkt") == 0);

  formatChance(30, text, sizeof(text));
  CHECK(strcmp(text, "30%") == 0);
  formatChance(0, text, sizeof(text));
  CHECK(strcmp(text, "0%") == 0);
  formatChance(-1, text, sizeof(text));
  CHECK(strcmp(text, "--") == 0);
  formatChance(140, text, sizeof(text));
  CHECK(strcmp(text, "100%") == 0);

  formatHour(15, text, sizeof(text));
  CHECK(strcmp(text, "15:00") == 0);
  formatHour(0, text, sizeof(text));
  CHECK(strcmp(text, "0:00") == 0);
}

void runWeatherTests() {
  testWeather();
  testWeatherEarlyAttempt();
  testWeatherKept();
  testWeatherLogic();
}
