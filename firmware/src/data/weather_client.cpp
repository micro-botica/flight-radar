#include "weather_client.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

void WeatherClient::setState(fetchhealth::State state, uint32_t now) {
  if (health_.set(state, now)) {
    Serial.printf("Weather: state %s\n", fetchhealth::stateName(state));
  }
}

void WeatherClient::update(bool wifiConnected, bool hasLocation, float lat, float lon) {
  const uint32_t now = millis();
  // Old weather is cleared after a while, so the screen never shows the
  // weather of hours ago as if it were current.
  if (weather_.valid && !health_.fresh(now, weathercore::kStaleMs)) {
    weather_ = Weather();
    Serial.printf("Weather: no new weather for %lu min, cleared\n",
                  (unsigned long)(weathercore::kStaleMs / 60000));
    if (callback_) callback_(weather_);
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
  uint32_t retryAfterMs = 0;
  const fetchhealth::State result = fetch(lat, lon, retryAfterMs);
  schedule_.fetched(millis(), lat, lon, result, retryAfterMs, esp_random());
  setState(result, millis());
  if (result == fetchhealth::State::Ok) {
    Serial.printf("Weather: %.1f C, code %d, wind %s %d Bft, rain %d%%\n",
                  weather_.temperatureC, weather_.weatherCode,
                  weather::windDirectionText(weather_.windDirectionDeg),
                  weather::beaufort(weather_.windSpeedMs), weather_.precipitationChance);
    if (callback_) callback_(weather_);
  } else {
    Serial.printf("Weather: fetch failed (%s), retry in %lu s\n",
                  fetchhealth::stateName(result), (unsigned long)(schedule_.waitMs() / 1000));
  }
}

fetchhealth::State WeatherClient::fetch(float lat, float lon, uint32_t& retryAfterMs) {
  // Public forecast data and nothing secret is sent, so the certificate is
  // not pinned (same as the postcode lookup).
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(8000);
  const char* headers[] = {"Retry-After"};
  http.collectHeaders(headers, 1);
  const String url = String("https://") + weathercore::kHost +
                     weathercore::requestPath(lat, lon).c_str();
  if (!http.begin(client, url)) return fetchhealth::State::Unreachable;
  const int code = http.GET();
  bool dataOk = false;
  if (code == HTTP_CODE_OK) {
    // Parse into a copy: a broken answer must not wipe the last good weather.
    Weather fresh = weather_;
    const String body = http.getString();
    dataOk = weathercore::parseResponse(body.c_str(), fresh) == weathercore::Result::Ok;
    if (dataOk) {
      weather_ = fresh;
    } else {
      Serial.println("Weather: could not read the answer");
    }
  } else {
    Serial.printf("Weather: HTTP %d\n", code);
    if (code == 429) retryAfterMs = fetchhealth::parseRetryAfterMs(http.header("Retry-After").c_str());
  }
  http.end();
  return fetchhealth::classify(code, dataOk);
}
