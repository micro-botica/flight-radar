#include "aircraft_client.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

namespace {

constexpr uint32_t kTaskStackBytes = 12 * 1024;  // TLS needs a large stack
constexpr UBaseType_t kTaskPriority = 1;         // Same as loop(), below Wi-Fi
constexpr uint32_t kPollMs = 250;                // How often the task checks the schedule

}  // namespace

void AircraftClient::begin() {
  if (lock_ != nullptr) return;
  lock_ = xSemaphoreCreateMutex();
  // Pinned to core 0, so the UI loop on core 1 keeps running during a fetch.
  xTaskCreatePinnedToCore(taskMain, "aircraft", kTaskStackBytes, this, kTaskPriority, nullptr,
                          0);
}

void AircraftClient::setTarget(bool wifiConnected, bool hasLocation, float lat, float lon,
                               int rangeKm) {
  if (lock_ == nullptr) return;
  xSemaphoreTake(lock_, portMAX_DELAY);
  target_.active = wifiConnected && hasLocation;
  target_.lat = lat;
  target_.lon = lon;
  target_.rangeKm = rangeKm;
  xSemaphoreGive(lock_);
}

bool AircraftClient::takeList(AircraftList& out) {
  if (lock_ == nullptr) return false;
  xSemaphoreTake(lock_, portMAX_DELAY);
  const bool fresh = hasNew_;
  if (fresh) {
    out.count = ready_.count;
    out.total = ready_.total;
    for (size_t i = 0; i < ready_.count; i++) out.items[i] = ready_.items[i];
    hasNew_ = false;
  }
  xSemaphoreGive(lock_);
  return fresh;
}

void AircraftClient::taskMain(void* self) { static_cast<AircraftClient*>(self)->run(); }

void AircraftClient::run() {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(kPollMs));
    xSemaphoreTake(lock_, portMAX_DELAY);
    const Target target = target_;
    xSemaphoreGive(lock_);
    if (!target.active) continue;
    if (!schedule_.due(millis(), target.lat, target.lon, target.rangeKm)) continue;

    const uint32_t start = millis();
    const bool ok = fetch(target, work_);
    schedule_.fetched(millis(), target.lat, target.lon, target.rangeKm, ok);
    if (ok) {
      xSemaphoreTake(lock_, portMAX_DELAY);
      ready_.count = work_.count;
      ready_.total = work_.total;
      for (size_t i = 0; i < work_.count; i++) ready_.items[i] = work_.items[i];
      hasNew_ = true;
      xSemaphoreGive(lock_);
      Serial.printf("Aircraft: %u in %d km (%u in the answer), %lu ms, free heap %u\n",
                    (unsigned)work_.count, target.rangeKm, (unsigned)work_.total,
                    (unsigned long)(millis() - start), (unsigned)ESP.getFreeHeap());
    } else {
      Serial.printf("Aircraft: fetch failed, retry in %lu s\n",
                    (unsigned long)(schedule_.waitMs() / 1000));
    }
  }
}

bool AircraftClient::fetch(const Target& target, AircraftList& out) {
  // Public data and nothing secret is sent, so the certificate is not pinned
  // (same as the weather and postcode lookups).
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(8000);
  http.setUserAgent("flight-radar/0.1 (ESP32)");
  const String url = String("https://") + aircraftfetch::kHost +
                     aircraftfetch::requestPath(target.lat, target.lon, target.rangeKm).c_str();
  if (!http.begin(client, url)) return false;
  const int code = http.GET();
  bool ok = false;
  if (code == HTTP_CODE_OK) {
    // With PSRAM a large answer (around 100 kB at 80 km) goes to PSRAM.
    const String body = http.getString();
    const aircraftparser::Result result =
        aircraftparser::parse(body.c_str(), body.length(), target.lat, target.lon, out);
    ok = result == aircraftparser::Result::Ok;
    if (!ok) Serial.printf("Aircraft: could not read the answer (%d)\n", (int)result);
  } else {
    Serial.printf("Aircraft: HTTP %d\n", code);
  }
  http.end();
  return ok;
}
