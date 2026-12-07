#include "weather_client.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

void WeatherClient::update(bool wifiConnected, bool hasLocation, float lat, float lon) {
  if (!wifiConnected || !hasLocation) return;
  const uint32_t now = millis();
  if (!schedule_.due(now, lat, lon)) return;
  const bool ok = fetch(lat, lon);
  schedule_.fetched(millis(), lat, lon, ok);
  if (ok) {
    Serial.printf("Weather: %.1f C, code %d, wind %s %d Bft, rain %d%%\n",
                  weather_.temperatureC, weather_.weatherCode,
                  weather::windDirectionText(weather_.windDirectionDeg),
                  weather::beaufort(weather_.windSpeedMs), weather_.precipitationChance);
    if (callback_) callback_(weather_);
  } else {
    Serial.printf("Weather: fetch failed, retry in %lu s\n",
                  (unsigned long)(schedule_.waitMs() / 1000));
  }
}

bool WeatherClient::fetch(float lat, float lon) {
  // Public forecast data and nothing secret is sent, so the certificate is
  // not pinned (same as the postcode lookup).
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(8000);
  const String url = String("https://") + weathercore::kHost +
                     weathercore::requestPath(lat, lon).c_str();
  if (!http.begin(client, url)) return false;
  const int code = http.GET();
  bool ok = false;
  if (code == HTTP_CODE_OK) {
    const String body = http.getString();
    ok = weathercore::parseResponse(body.c_str(), weather_) == weathercore::Result::Ok;
    if (!ok) Serial.println("Weather: could not read the answer");
  } else {
    Serial.printf("Weather: HTTP %d\n", code);
  }
  http.end();
  return ok;
}
