#include "weather_client.h"

#include <Arduino.h>

#include "data/background_fetcher.h"
#include "data/https_get.h"

void WeatherClient::setState(fetchhealth::State state, uint32_t now) {
  if (health_.set(state, now)) {
    Serial.printf("Weather: state %s\n", fetchhealth::stateName(state));
  }
}

void WeatherClient::update(bool wifiConnected, bool hasLocation, float lat, float lon,
                           fetchhealth::State aircraft) {
  const uint32_t now = millis();
  // Old weather is cleared after a while, so the screen never shows the
  // weather of hours ago as if it were current.
  if (weather_.valid && !health_.fresh(now, weathercore::kStaleMs)) {
    weather_ = Weather();
    Serial.printf("Weather: no new weather for %lu min, cleared\n",
                  (unsigned long)(weathercore::kStaleMs / 60000));
    if (callback_) callback_(weather_);
  }
  applyResult(lat, lon);
  // The weather of the old place must not show under the new profile name
  // while the background task fetches the new one.
  if (hasLocation && weather_.valid &&
      !weathercore::samePlace(lat, lon, weatherLat_, weatherLon_)) {
    weather_ = Weather();
    Serial.println("Weather: other place, old weather cleared");
    if (callback_) callback_(weather_);
  }
  if (fetcher_.busy(bgjobs::Kind::Weather)) return;  // The answer is not in yet
  if (schedule_.aircraftState(now, aircraft)) {
    Serial.println("Weather: aircraft work again, early attempt");
  }
  if (!hasLocation) {
    setState(fetchhealth::State::Idle, now);
    return;
  }
  if (!wifiConnected) {
    setState(fetchhealth::State::NoNetwork, now);
    return;
  }
  if (!schedule_.due(now, lat, lon)) return;
  fetcher_.requestWeather(lat, lon);
}

// Applies an answer from the background task. `lat` and `lon` are where the
// weather is needed now: an answer for a place that is no longer active is
// not shown, but it still counts for the schedule, which then asks for the
// new place.
void WeatherClient::applyResult(float lat, float lon) {
  BackgroundFetcher::WeatherResult r;
  if (!fetcher_.takeWeather(r)) return;
  const uint32_t now = millis();
  schedule_.fetched(now, r.lat, r.lon, r.state, r.retryAfterMs, esp_random());
  setState(r.state, now);
  if (r.state != fetchhealth::State::Ok) {
    Serial.printf("Weather: fetch failed (%s), retry in %lu s\n", fetchhealth::stateName(r.state),
                  (unsigned long)(schedule_.waitMs() / 1000));
    return;
  }
  if (!weathercore::samePlace(lat, lon, r.lat, r.lon)) {
    Serial.println("Weather: location changed during the fetch, answer dropped");
    return;
  }
  weather_ = r.weather;
  weatherLat_ = r.lat;
  weatherLon_ = r.lon;
  Serial.printf("Weather: %.1f C, code %d, wind %s %d Bft, rain %d%%\n", weather_.temperatureC,
                weather_.weatherCode, weather::windDirectionText(weather_.windDirectionDeg),
                weather::beaufort(weather_.windSpeedMs), weather_.precipitationChance);
  if (callback_) callback_(weather_);
}

fetchhealth::State fetchWeather(float lat, float lon, Weather& out, uint32_t& retryAfterMs) {
  HttpsGet request(32 * 1024);  // The answer is a few kB
  const char* headers[] = {"Retry-After"};
  request.collectHeaders(headers, 1);
  const int code = request.get(weathercore::kHost, weathercore::requestPath(lat, lon).c_str());
  bool dataOk = false;
  if (code == HTTP_CODE_OK) {
    // Parse into a copy: a broken answer must not change `out`.
    Weather fresh;
    dataOk = weathercore::parseResponse(request.body(), fresh) == weathercore::Result::Ok;
    if (dataOk) {
      out = fresh;
    } else {
      Serial.println("Weather: could not read the answer");
    }
  } else {
    Serial.printf("Weather: HTTP %d after %lu ms\n", code, (unsigned long)request.elapsedMs());
    if (code == 429) retryAfterMs = fetchhealth::parseRetryAfterMs(request.header("Retry-After").c_str());
  }
  return fetchhealth::classify(code, dataOk);
}
