#include "aircraft_client.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>

namespace {

constexpr uint32_t kTaskStackBytes = 12 * 1024;  // TLS needs a large stack
constexpr UBaseType_t kTaskPriority = 1;         // Same as loop(), below Wi-Fi
constexpr uint32_t kPollMs = 250;                // How often the task checks the schedule
constexpr size_t kMaxBodyBytes = 512 * 1024;     // Far above the ~100 kB of a busy 80 km answer

// Collects the HTTP answer in PSRAM, so a large answer does not take the
// internal heap that Wi-Fi, TLS and LVGL need. HTTPClient::writeToStream()
// writes the body into it (it also handles chunked answers). Falls back to
// the normal heap only when the board has no PSRAM.
class PsramBody : public Stream {
 public:
  ~PsramBody() { heap_caps_free(data_); }

  const char* data() const { return data_ != nullptr ? data_ : ""; }
  size_t length() const { return length_; }
  bool overflow() const { return overflow_; }

  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* buf, size_t size) override {
    if (overflow_) return 0;
    if (length_ + size + 1 > capacity_ && !grow(length_ + size + 1)) {
      overflow_ = true;
      return 0;
    }
    memcpy(data_ + length_, buf, size);
    length_ += size;
    data_[length_] = '\0';
    return size;
  }

  // Only written to, never read from.
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}

 private:
  bool grow(size_t needed) {
    if (needed > kMaxBodyBytes) return false;
    size_t capacity = capacity_ == 0 ? 16 * 1024 : capacity_;
    while (capacity < needed) capacity *= 2;
    if (capacity > kMaxBodyBytes) capacity = kMaxBodyBytes;
    const uint32_t caps = psramFound() ? MALLOC_CAP_SPIRAM : MALLOC_CAP_DEFAULT;
    char* bigger = static_cast<char*>(heap_caps_realloc(data_, capacity, caps));
    if (bigger == nullptr) return false;  // data_ is still valid and freed later
    data_ = bigger;
    capacity_ = capacity;
    return true;
  }

  char* data_ = nullptr;
  size_t length_ = 0;
  size_t capacity_ = 0;
  bool overflow_ = false;
};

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
  const bool active = wifiConnected && hasLocation;
  // A list that was fetched for another place is stale: drop it, so the
  // radar never shows the aircraft of the previous place.
  if (!active || !aircraftfetch::samePlace(lat, lon, target_.lat, target_.lon)) hasNew_ = false;
  target_.active = active;
  target_.wifi = wifiConnected;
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

AircraftClient::Status AircraftClient::status() {
  Status out;
  if (lock_ == nullptr) return out;
  xSemaphoreTake(lock_, portMAX_DELAY);
  out.state = health_.state();
  out.retryInMs = schedule_.retryInMs(millis());
  out.quotaLimit = quota_.limit;
  out.quotaRemaining = quota_.remaining;
  xSemaphoreGive(lock_);
  return out;
}

// Called by the task. One log line per change of state.
void AircraftClient::setState(fetchhealth::State state, uint32_t now) {
  xSemaphoreTake(lock_, portMAX_DELAY);
  const bool changed = health_.set(state, now);
  xSemaphoreGive(lock_);
  if (changed) Serial.printf("Aircraft: state %s\n", fetchhealth::stateName(state));
}

void AircraftClient::taskMain(void* self) { static_cast<AircraftClient*>(self)->run(); }

void AircraftClient::run() {
  using fetchhealth::State;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(kPollMs));
    xSemaphoreTake(lock_, portMAX_DELAY);
    const Target target = target_;
    xSemaphoreGive(lock_);
    if (!target.active) {
      setState(target.wifi ? State::Idle : State::NoNetwork, millis());
      continue;
    }
    if (!schedule_.due(millis(), target.lat, target.lon, target.rangeKm)) continue;

    const uint32_t start = millis();
    uint32_t retryAfterMs = 0;
    fetchhealth::Quota quota;
    const State answer = fetch(target, work_, retryAfterMs, quota);
    // A good answer that used the last request of the quota still delivers
    // its list, but the next request waits for the quota reset.
    const State scheduled = fetchhealth::afterAnswer(answer, quota);
    xSemaphoreTake(lock_, portMAX_DELAY);
    schedule_.fetched(millis(), target.lat, target.lon, target.rangeKm, scheduled,
                      fetchhealth::waitHintMs(scheduled, retryAfterMs, quota), esp_random());
    if (quota.known()) quota_ = quota;
    xSemaphoreGive(lock_);

    if (answer == State::Ok) {
      xSemaphoreTake(lock_, portMAX_DELAY);
      // The place may have changed while the request ran: then this list
      // belongs to the old place and is thrown away.
      const bool current =
          target_.active && aircraftfetch::samePlace(target_.lat, target_.lon, target.lat, target.lon);
      if (current) {
        ready_.count = work_.count;
        ready_.total = work_.total;
        for (size_t i = 0; i < work_.count; i++) ready_.items[i] = work_.items[i];
        hasNew_ = true;
      }
      const bool changed = health_.set(scheduled, millis(), true);
      xSemaphoreGive(lock_);
      if (changed) Serial.printf("Aircraft: state %s\n", fetchhealth::stateName(scheduled));
      if (!current) {
        Serial.println("Aircraft: location changed during the fetch, list dropped");
        continue;
      }
      Serial.printf("Aircraft: %u in %d km (%u in the answer), %lu ms, free heap %u\n",
                    (unsigned)work_.count, target.rangeKm, (unsigned)work_.total,
                    (unsigned long)(millis() - start), (unsigned)ESP.getFreeHeap());
    } else {
      setState(answer, millis());
      Serial.printf("Aircraft: fetch failed (%s), retry in %lu s\n", fetchhealth::stateName(answer),
                    (unsigned long)(schedule_.waitMs() / 1000));
    }
    if (quota.known()) {
      Serial.printf("Aircraft: quota %ld of %ld left, full again in %lu s\n", quota.remaining,
                    quota.limit, (unsigned long)(quota.resetMs / 1000));
    }
    if (scheduled == State::RateLimited) {
      Serial.printf("Aircraft: rate limited, next request in %lu s\n",
                    (unsigned long)(schedule_.waitMs() / 1000));
    }
  }
}

fetchhealth::State AircraftClient::fetch(const Target& target, AircraftList& out,
                                         uint32_t& retryAfterMs, fetchhealth::Quota& quota) {
  // Public data and nothing secret is sent, so the certificate is not pinned
  // (same as the weather and postcode lookups).
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(8000);
  http.setUserAgent("flight-radar/0.1 (ESP32)");
  const char* headers[] = {"Retry-After", "x-ratelimit-limit", "x-ratelimit-remaining",
                           "x-ratelimit-reset"};
  http.collectHeaders(headers, sizeof(headers) / sizeof(headers[0]));
  const String url = String("https://") + aircraftfetch::kHost +
                     aircraftfetch::requestPath(target.lat, target.lon, target.rangeKm).c_str();
  if (!http.begin(client, url)) return fetchhealth::State::Unreachable;
  const int code = http.GET();
  if (code > 0) {
    quota = fetchhealth::parseQuota(http.header("x-ratelimit-limit").c_str(),
                                    http.header("x-ratelimit-remaining").c_str(),
                                    http.header("x-ratelimit-reset").c_str());
    retryAfterMs = fetchhealth::parseRetryAfterMs(http.header("Retry-After").c_str());
  }
  bool ok = false;
  if (code == HTTP_CODE_OK) {
    PsramBody body;
    const int written = http.writeToStream(&body);
    if (written < 0 || body.overflow()) {
      Serial.printf("Aircraft: could not receive the answer (%d, %u bytes%s)\n", written,
                    (unsigned)body.length(), body.overflow() ? ", too large or out of memory" : "");
    } else {
      const aircraftparser::Result result =
          aircraftparser::parse(body.data(), body.length(), target.lat, target.lon, out);
      ok = result == aircraftparser::Result::Ok;
      if (!ok) Serial.printf("Aircraft: could not read the answer (%d)\n", (int)result);
    }
  } else {
    Serial.printf("Aircraft: HTTP %d\n", code);
  }
  http.end();
  return fetchhealth::classify(code, ok);
}
