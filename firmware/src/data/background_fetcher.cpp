#include "background_fetcher.h"

#include <Arduino.h>
#include <string.h>

#include "data/geocoder.h"
#include "data/ip_location.h"
#include "data/weather_client.h"

namespace {

constexpr uint32_t kTaskStackBytes = 12 * 1024;  // TLS needs a large stack, as for the aircraft
constexpr UBaseType_t kTaskPriority = 1;         // Same as loop(), below Wi-Fi
constexpr uint32_t kPollMs = 100;                // How often the task looks for a new job

}  // namespace

void BackgroundFetcher::begin() {
  if (lock_ != nullptr) return;
  lock_ = xSemaphoreCreateMutex();
  // Pinned to core 0 like the aircraft task, so the UI loop on core 1 keeps
  // running during a fetch.
  xTaskCreatePinnedToCore(taskMain, "fetch", kTaskStackBytes, this, kTaskPriority, nullptr, 0);
}

bool BackgroundFetcher::request(bgjobs::Kind kind) {
  // Before begin() nothing runs the jobs: do not queue anything.
  if (lock_ == nullptr) return false;
  xSemaphoreTake(lock_, portMAX_DELAY);
  const bool ok = board_.request(kind);
  xSemaphoreGive(lock_);
  return ok;
}

bool BackgroundFetcher::requestPostcode(int profileIndex, const char* postcode) {
  if (lock_ == nullptr) return false;
  xSemaphoreTake(lock_, portMAX_DELAY);
  const bool ok = board_.request(bgjobs::Kind::Postcode);
  if (ok) {
    postcode_ = PostcodeResult();
    postcode_.profileIndex = profileIndex;
    strncpy(postcode_.postcode, postcode, sizeof(postcode_.postcode) - 1);
  }
  xSemaphoreGive(lock_);
  return ok;
}

bool BackgroundFetcher::requestIpLocation() { return request(bgjobs::Kind::IpLocation); }

bool BackgroundFetcher::requestWeather(float lat, float lon) {
  if (lock_ == nullptr) return false;
  xSemaphoreTake(lock_, portMAX_DELAY);
  const bool ok = board_.request(bgjobs::Kind::Weather);
  if (ok) {
    weather_.lat = lat;
    weather_.lon = lon;
    weather_.state = fetchhealth::State::Idle;
    weather_.retryAfterMs = 0;
  }
  xSemaphoreGive(lock_);
  return ok;
}

bool BackgroundFetcher::busy(bgjobs::Kind kind) {
  if (lock_ == nullptr) return false;
  xSemaphoreTake(lock_, portMAX_DELAY);
  const bool b = board_.busy(kind);
  xSemaphoreGive(lock_);
  return b;
}

bool BackgroundFetcher::take(bgjobs::Kind kind) {
  // Called with lock_ held.
  return board_.take(kind);
}

bool BackgroundFetcher::takePostcode(PostcodeResult& out) {
  if (lock_ == nullptr) return false;
  xSemaphoreTake(lock_, portMAX_DELAY);
  const bool ok = take(bgjobs::Kind::Postcode);
  if (ok) out = postcode_;
  xSemaphoreGive(lock_);
  return ok;
}

bool BackgroundFetcher::takeIpLocation(IpResult& out) {
  if (lock_ == nullptr) return false;
  xSemaphoreTake(lock_, portMAX_DELAY);
  const bool ok = take(bgjobs::Kind::IpLocation);
  if (ok) out = ip_;
  xSemaphoreGive(lock_);
  return ok;
}

bool BackgroundFetcher::takeWeather(WeatherResult& out) {
  if (lock_ == nullptr) return false;
  xSemaphoreTake(lock_, portMAX_DELAY);
  const bool ok = take(bgjobs::Kind::Weather);
  if (ok) out = weather_;
  xSemaphoreGive(lock_);
  return ok;
}

void BackgroundFetcher::taskMain(void* self) { static_cast<BackgroundFetcher*>(self)->run(); }

void BackgroundFetcher::run() {
  using bgjobs::Kind;
  // Only used by the task: the network call works on these copies, so the
  // lock is never held while waiting for the network.
  static PostcodeResult postcode;
  static WeatherResult weather;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(kPollMs));
    Kind kind;
    xSemaphoreTake(lock_, portMAX_DELAY);
    const bool started = board_.start(kind);
    if (started) {
      postcode = postcode_;
      weather.lat = weather_.lat;
      weather.lon = weather_.lon;
    }
    xSemaphoreGive(lock_);
    if (!started) continue;

    const uint32_t start = millis();
    switch (kind) {
      case Kind::Postcode: {
        postcode.lat = 0.0f;
        postcode.lon = 0.0f;
        postcode.result = geocodePostcode(String(postcode.postcode), postcode.lat, postcode.lon);
        xSemaphoreTake(lock_, portMAX_DELAY);
        postcode_ = postcode;
        board_.finish(kind);
        xSemaphoreGive(lock_);
        Serial.printf("Background: postcode lookup took %lu ms\n",
                      (unsigned long)(millis() - start));
        break;
      }
      case Kind::IpLocation: {
        IpResult ip;
        ip.ok = fetchIpLocation(ip.lat, ip.lon);
        xSemaphoreTake(lock_, portMAX_DELAY);
        ip_ = ip;
        board_.finish(kind);
        xSemaphoreGive(lock_);
        Serial.printf("Background: IP location took %lu ms\n", (unsigned long)(millis() - start));
        break;
      }
      case Kind::Weather: {
        weather.retryAfterMs = 0;
        weather.state = fetchWeather(weather.lat, weather.lon, weather.weather, weather.retryAfterMs);
        xSemaphoreTake(lock_, portMAX_DELAY);
        weather_ = weather;
        board_.finish(kind);
        xSemaphoreGive(lock_);
        Serial.printf("Background: weather took %lu ms\n", (unsigned long)(millis() - start));
        break;
      }
    }
  }
}
