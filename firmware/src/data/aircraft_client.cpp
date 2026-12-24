#include "aircraft_client.h"

#include <Arduino.h>
#include <WiFi.h>

#include "data/https_get.h"
#include "data/weather_core.h"
#include "model/list_memory.h"

namespace {

constexpr uint32_t kTaskStackBytes = 12 * 1024;  // TLS needs a large stack
constexpr UBaseType_t kTaskPriority = 1;         // Same as loop(), below Wi-Fi
constexpr uint32_t kPollMs = 250;                // How often the task checks the schedule
constexpr size_t kMaxBodyBytes = 512 * 1024;     // Far above the ~100 kB of a busy 80 km answer

// "Geen internet" or "Geen antwoord" (#14): when adsb.fi gave no answer at
// all, try to open a connection to the weather service, which the board uses
// anyway. Only a TCP connect, no TLS and no request. When that fails too, the
// internet is down rather than adsb.fi.
bool otherServerReachable() {
  WiFiClient probe;
  const bool ok = probe.connect(weathercore::kHost, 443, fetchbudget::kProbeConnectMs) == 1;
  probe.stop();
  return ok;
}

}  // namespace

void AircraftClient::begin() {
  if (lock_ != nullptr) return;
  ready_ = allocateList<AircraftList>(1);
  work_ = allocateList<AircraftList>(1);
  if (ready_ == nullptr || work_ == nullptr) {
    // lock_ stays nullptr: every other function then does nothing.
    Serial.println("Aircraft: no memory for the lists, nothing is fetched");
    return;
  }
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
  // A list that was fetched for another place or range is stale: drop it, so
  // the radar never shows the aircraft of the previous place, or an empty sky
  // for a range that was not asked yet.
  if (!active || !aircraftfetch::sameTarget(lat, lon, rangeKm, target_.lat, target_.lon,
                                            target_.rangeKm)) {
    hasNew_ = false;
  }
  if (active) leaveNoNetwork(millis());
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
    out.count = ready_->count;
    out.total = ready_->total;
    for (size_t i = 0; i < ready_->count; i++) out.items[i] = ready_->items[i];
    hasNew_ = false;
  }
  xSemaphoreGive(lock_);
  return fresh;
}

void AircraftClient::retryNow() {
  if (lock_ == nullptr) return;
  xSemaphoreTake(lock_, portMAX_DELAY);
  retryRequested_ = true;
  xSemaphoreGive(lock_);
}

void AircraftClient::setPaused(bool paused) {
  if (lock_ == nullptr) return;
  xSemaphoreTake(lock_, portMAX_DELAY);
  paused_ = paused;
  xSemaphoreGive(lock_);
}

AircraftClient::Status AircraftClient::status() {
  Status out;
  if (lock_ == nullptr) {
    out.state = fetchhealth::State::ServerError;  // "Geen gegevens" on the radar
    return out;
  }
  xSemaphoreTake(lock_, portMAX_DELAY);
  out.state = health_.state();
  out.retryInMs = schedule_.retryInMs(millis());
  out.quotaLimit = quota_.limit;
  out.quotaRemaining = quota_.remaining;
  out.fetchingForMs = fetching_ ? millis() - fetchStart_ : 0;
  out.attempting = attempting_ || retryRequested_;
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

// Wi-Fi is back: "no network" is over at once, not only after the first
// attempt. Otherwise every start would show "Geen gegevens" first (#174).
void AircraftClient::leaveNoNetwork(uint32_t now) {
  if (health_.state() != fetchhealth::State::NoNetwork) return;
  health_.set(schedule_.reconnected(now), now);
}

void AircraftClient::taskMain(void* self) { static_cast<AircraftClient*>(self)->run(); }

void AircraftClient::run() {
  using fetchhealth::State;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(kPollMs));
    xSemaphoreTake(lock_, portMAX_DELAY);
    const Target target = target_;
    // "Opnieuw": the schedule makes the next request due at once (or after
    // the minimum gap). Ignored while rate limited.
    const bool retry = retryRequested_ && target.active;
    if (retry) schedule_.retryNow();
    if (target.active) leaveNoNetwork(millis());
    retryRequested_ = false;
    xSemaphoreGive(lock_);
    if (retry) Serial.println("Aircraft: retry requested");
    if (!target.active) {
      setState(target.wifi ? State::Idle : State::NoNetwork, millis());
      continue;
    }
    if (!schedule_.due(millis(), target.lat, target.lon, target.rangeKm)) continue;
    xSemaphoreTake(lock_, portMAX_DELAY);
    const bool paused = paused_;
    if (!paused) attempting_ = true;
    xSemaphoreGive(lock_);
    if (paused) continue;

    const uint32_t start = millis();
    uint32_t retryAfterMs = 0;
    fetchhealth::Quota quota;
    const State answer = fetch(target, *work_, retryAfterMs, quota);
    // A good answer that used the last request of the quota still delivers
    // its list, but the next request waits for the quota reset.
    const State scheduled = fetchhealth::afterAnswer(answer, quota);
    xSemaphoreTake(lock_, portMAX_DELAY);
    schedule_.fetched(millis(), target.lat, target.lon, target.rangeKm, scheduled,
                      fetchhealth::waitHintMs(scheduled, retryAfterMs, quota), esp_random());
    if (quota.known()) quota_ = quota;
    fetching_ = false;
    attempting_ = false;
    xSemaphoreGive(lock_);

    if (answer == State::Ok) {
      xSemaphoreTake(lock_, portMAX_DELAY);
      // The place or range may have changed while the request ran: then this
      // list belongs to the old one and is thrown away.
      const bool current =
          target_.active && aircraftfetch::sameTarget(target_.lat, target_.lon, target_.rangeKm,
                                                      target.lat, target.lon, target.rangeKm);
      if (current) {
        ready_->count = work_->count;
        ready_->total = work_->total;
        for (size_t i = 0; i < work_->count; i++) ready_->items[i] = work_->items[i];
        hasNew_ = true;
      }
      const bool changed = health_.set(scheduled, millis(), true);
      xSemaphoreGive(lock_);
      if (changed) Serial.printf("Aircraft: state %s\n", fetchhealth::stateName(scheduled));
      if (!current) {
        Serial.println("Aircraft: location or range changed during the fetch, list dropped");
        continue;
      }
      Serial.printf("Aircraft: %u in %d km (%u in the answer), %lu ms, free heap %u, "
                    "largest block %u\n",
                    (unsigned)work_->count, target.rangeKm, (unsigned)work_->total,
                    (unsigned long)(millis() - start), (unsigned)ESP.getFreeHeap(),
                    (unsigned)ESP.getMaxAllocHeap());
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
  // At most fetchbudget::kAttemptMs, the answer goes to PSRAM (see HttpsGet).
  HttpsGet request(kMaxBodyBytes);
  const char* headers[] = {"Retry-After", "x-ratelimit-limit", "x-ratelimit-remaining",
                           "x-ratelimit-reset"};
  request.collectHeaders(headers, sizeof(headers) / sizeof(headers[0]));
  // From here on status() reports how long the request runs (not counting
  // the wait while the background task has its turn).
  request.onStart([this](uint32_t now) {
    xSemaphoreTake(lock_, portMAX_DELAY);
    fetching_ = true;
    fetchStart_ = now;
    xSemaphoreGive(lock_);
  });
  const int code = request.get(
      aircraftfetch::kHost,
      aircraftfetch::requestPath(target.lat, target.lon, target.rangeKm).c_str());
  if (code > 0) {
    quota = fetchhealth::parseQuota(request.header("x-ratelimit-limit").c_str(),
                                    request.header("x-ratelimit-remaining").c_str(),
                                    request.header("x-ratelimit-reset").c_str());
    retryAfterMs = fetchhealth::parseRetryAfterMs(request.header("Retry-After").c_str());
  }
  // No HTTP answer at all: is it adsb.fi or the internet? A failed name
  // lookup means no internet. A too large answer or our own lock are no
  // network problems and stay "Geen antwoord".
  if (code == HttpsGet::kErrorDns) {
    Serial.println("Aircraft: name lookup failed, no internet");
    return aircraftfetch::noAnswerState(true, false);
  }
  if (code <= 0 && code != HttpsGet::kErrorTooLarge && code != HttpsGet::kErrorBusy) {
    Serial.printf("Aircraft: HTTP %d after %lu ms\n", code, (unsigned long)request.elapsedMs());
    if (!fetchbudget::probeFits(request.elapsedMs())) {
      return aircraftfetch::noAnswerState(false, true);
    }
    const bool other = otherServerReachable();
    Serial.printf("Aircraft: weather service %s\n", other ? "reachable" : "not reachable either");
    return aircraftfetch::noAnswerState(false, other);
  }
  bool ok = false;
  if (code == HTTP_CODE_OK) {
    const aircraftparser::Result result =
        aircraftparser::parse(request.body(), request.length(), target.lat, target.lon, out);
    ok = result == aircraftparser::Result::Ok;
    if (!ok) Serial.printf("Aircraft: could not read the answer (%d)\n", (int)result);
  } else if (code == HttpsGet::kErrorTooLarge) {
    Serial.printf("Aircraft: could not receive the answer (too large or out of memory)\n");
  } else {
    Serial.printf("Aircraft: HTTP %d after %lu ms\n", code, (unsigned long)request.elapsedMs());
  }
  return fetchhealth::classify(code, ok);
}
