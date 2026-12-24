#pragma once

// Pure rules for "Geen gegevens" (7g, issue #14) and for aircraft that get no
// new data (style guide v6, "Meldingen op de radar": "Wanneer welke melding",
// "Vliegtuigen zonder nieuwe gegevens", "Nieuwe pogingen" and "Teksten").
// Free of LVGL and Arduino, so the firmware, the simulator and the native
// tests use the same rules.

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "data/fetch_budget.h"
#include "data/fetch_health.h"
#include "radar_notice_logic.h"

// Why there is no data, for the second line of 7g.
enum class RadarNoDataReason : uint8_t {
  NoInternet,  // "Geen internet": Wi-Fi works, the internet does not
  NoAnswer,    // "Geen antwoord": the server does not answer, answers with an
               // error code or with something that cannot be read
  Busy,        // "Te druk": too many requests (HTTP 429), no button
};

constexpr RadarNoDataReason radarNoDataReason(fetchhealth::State s) {
  return s == fetchhealth::State::NoInternet || s == fetchhealth::State::NoNetwork
             ? RadarNoDataReason::NoInternet
         : s == fetchhealth::State::RateLimited ? RadarNoDataReason::Busy
                                                : RadarNoDataReason::NoAnswer;
}

constexpr const char* radarNoDataReasonText(RadarNoDataReason r) {
  return r == RadarNoDataReason::NoInternet ? "Geen internet"
         : r == RadarNoDataReason::Busy     ? "Te druk"
                                            : "Geen antwoord";
}

// Fetching fails: the last attempt failed, or the attempt that runs now has
// had no answer for fetchbudget::kAttemptMs (8 s). The second case covers an
// attempt that cannot be cut short in time (a slow DNS lookup).
inline bool radarFetchFailing(fetchhealth::State s, uint32_t fetchingForMs) {
  return fetchhealth::isFailure(s) || fetchingForMs >= fetchbudget::kAttemptMs;
}

// The wait until the next attempt: under 1 min per second ("30 s"), from
// 1 min in whole minutes, rounded up ("2 min").
inline void radarRetryInText(uint32_t ms, char* out, size_t size) {
  if (size == 0) return;
  const uint32_t seconds = ms / 1000 + (ms % 1000 != 0 ? 1 : 0);
  if (seconds < 60) {
    snprintf(out, size, "%u s", static_cast<unsigned>(seconds));
  } else {
    snprintf(out, size, "%u min", static_cast<unsigned>((seconds + 59) / 60));
  }
}

constexpr const char* kRadarNoDataRetrying = "Bezig met nieuwe poging";

// What the aircraft fetch is doing, as the fetch code reports it.
struct RadarFetchStatus {
  fetchhealth::State state = fetchhealth::State::Idle;
  bool attempting = false;     // An attempt runs now, or "Opnieuw" asked for one
  uint32_t fetchingForMs = 0;  // How long the running attempt takes so far
  uint32_t retryInMs = 0;      // Time until the next attempt
};

// What 7g shows: whether fetching fails, the second line and the button.
struct RadarNoDataView {
  bool failing = false;
  RadarNoDataReason reason = RadarNoDataReason::NoAnswer;
  char line[48] = "";
  RadarNoticeButton button = RadarNoticeButton::None;
};

// While an attempt runs (or is about to: no wait left) the line says
// "Bezig met nieuwe poging" and "Opnieuw" is disabled. Otherwise the reason
// and the countdown, with "Opnieuw" enabled. "Te druk" never has a button:
// asking again makes it worse. An attempt without an answer for 8 s counts
// as "Geen antwoord".
inline RadarNoDataView radarNoDataView(const RadarFetchStatus& f) {
  RadarNoDataView v;
  v.failing = radarFetchFailing(f.state, f.fetchingForMs);
  if (!v.failing) return v;
  v.reason = fetchhealth::isFailure(f.state) ? radarNoDataReason(f.state)
                                             : RadarNoDataReason::NoAnswer;
  const bool retrying = f.attempting || f.fetchingForMs > 0 || f.retryInMs == 0;
  if (retrying) {
    snprintf(v.line, sizeof(v.line), "%s", kRadarNoDataRetrying);
  } else {
    char wait[12];
    radarRetryInText(f.retryInMs, wait, sizeof(wait));
    snprintf(v.line, sizeof(v.line), "%s, opnieuw over %s", radarNoDataReasonText(v.reason), wait);
  }
  v.button = v.reason == RadarNoDataReason::Busy ? RadarNoticeButton::None
             : retrying                          ? RadarNoticeButton::Disabled
                                                 : RadarNoticeButton::Enabled;
  return v;
}

// Aircraft without new data (style guide, "Vliegtuigen zonder nieuwe
// gegevens"): grey after 30 s, gone after 60 s. Those limits fit a fetch every
// 10 s; when the firmware fetches less often than once per 15 s, they become
// 2 and 4 times the interval.
constexpr uint32_t kRadarGreyAfterMs = 30UL * 1000UL;
constexpr uint32_t kRadarGoneAfterMs = 60UL * 1000UL;
constexpr uint32_t kRadarStaleIntervalMs = 15UL * 1000UL;

constexpr uint32_t radarGreyAfterMs(uint32_t fetchIntervalMs) {
  return fetchIntervalMs > kRadarStaleIntervalMs ? 2 * fetchIntervalMs : kRadarGreyAfterMs;
}
constexpr uint32_t radarGoneAfterMs(uint32_t fetchIntervalMs) {
  return fetchIntervalMs > kRadarStaleIntervalMs ? 4 * fetchIntervalMs : kRadarGoneAfterMs;
}

enum class RadarAircraftAge : uint8_t {
  Fresh,  // As they are
  Grey,   // Aircraft, callsigns and the count in Gedempt
  Gone,   // Off the radar; 7g shows when fetching fails
};

// `haveList`: aircraft of a list are on the radar, `ageMs` since that list
// arrived, `fetchIntervalMs` how often the firmware fetches when all is well.
constexpr RadarAircraftAge radarAircraftAge(bool haveList, uint32_t ageMs,
                                            uint32_t fetchIntervalMs) {
  return !haveList                                   ? RadarAircraftAge::Fresh
         : ageMs >= radarGoneAfterMs(fetchIntervalMs) ? RadarAircraftAge::Gone
         : ageMs >= radarGreyAfterMs(fetchIntervalMs) ? RadarAircraftAge::Grey
                                                      : RadarAircraftAge::Fresh;
}
