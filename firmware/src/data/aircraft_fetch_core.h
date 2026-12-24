#pragma once

// Pure logic of the aircraft fetch (no hardware, runs on a PC): the adsb.fi
// request and when to fetch again. See docs/decisions.md, "Aircraft data".

#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include <string>

#include "data/fetch_health.h"

namespace aircraftfetch {

// adsb.fi open data: no key, at most 1 request a second, non-commercial use.
// adsb.lol allows only 500 requests a day without a key (issue #182).
constexpr const char* kHost = "opendata.adsb.fi";
constexpr uint32_t kIntervalMs = 10UL * 1000UL;  // 1 request per 10 s, see decisions
// Retries after a failure (style guide version 6): 10 s, 30 s, 60 s and then
// every 2 minutes. A success starts again at 10 s.
constexpr uint32_t kRetryStepsMs[] = {10UL * 1000UL, 30UL * 1000UL, 60UL * 1000UL,
                                      2UL * 60UL * 1000UL};
constexpr int kRetryStepCount = sizeof(kRetryStepsMs) / sizeof(kRetryStepsMs[0]);
constexpr uint32_t kRetryBaseMs = kRetryStepsMs[0];                    // first retry
constexpr uint32_t kRetryCapMs = kRetryStepsMs[kRetryStepCount - 1];  // longest retry delay
constexpr uint32_t kMinGapMs = 2UL * 1000UL;           // the server allows 1 request per second
// After a 429 without Retry-After (style guide version 6).
constexpr uint32_t kRateLimitNoHintMs = 2UL * 60UL * 1000UL;
// How long aircraft stay on the radar without a new list (grey after 30 s,
// gone after 60 s) is decided by radarAircraftAge() in
// ui/radar_no_data_logic.h, from kIntervalMs.
constexpr float kKmPerNm = 1.852f;
constexpr int kMaxRadiusNm = 250;  // adsb.fi limit for distance queries

// Query radius in nautical miles for a range in km, rounded up so the whole
// radar is covered: 20 km is 11 nm, 40 km is 22 nm, 80 km is 44 nm.
inline int radiusNm(int rangeKm) {
  if (rangeKm <= 0) return 1;
  const int nm = static_cast<int>(ceilf(static_cast<float>(rangeKm) / kKmPerNm - 0.001f));
  return nm < 1 ? 1 : (nm > kMaxRadiusNm ? kMaxRadiusNm : nm);
}

// Request path for a point and range:
// /api/v2/lat/{lat}/lon/{lon}/dist/{radius nm}.
// Four decimals (about 10 m) are plenty for a radar of tens of km.
inline std::string requestPath(float lat, float lon, int rangeKm) {
  char buf[64];
  snprintf(buf, sizeof(buf), "/api/v2/lat/%.4f/lon/%.4f/dist/%d", lat, lon, radiusNm(rangeKm));
  return buf;
}

// True when two points are the same place for the radar: within about 1 km.
// Smaller changes are rounding of the same postcode.
inline bool samePlace(float lat1, float lon1, float lat2, float lon2) {
  return fabsf(lat1 - lat2) <= 0.01f && fabsf(lon1 - lon2) <= 0.01f;
}

// True when a list that was fetched for one place and range can be shown for
// the other. A list for a smaller range would claim that nothing flies
// further away, so the range counts too.
inline bool sameTarget(float lat1, float lon1, int rangeKm1, float lat2, float lon2, int rangeKm2) {
  return rangeKm1 == rangeKm2 && samePlace(lat1, lon1, lat2, lon2);
}

// Remembers the place and range the aircraft on screen belong to. When the
// active profile moves to another place or range, or loses its location, the
// old aircraft must go at once instead of staying until the next fetch (style
// guide, "Andere locatie of ander bereik").
class PlaceWatch {
 public:
  // Returns true when (hasLocation, lat, lon, rangeKm) is another place or
  // range than at the previous call. The first call compares against "no
  // location".
  bool changed(bool hasLocation, float lat, float lon, int rangeKm) {
    const bool moved = hasLocation != has_ ||
                       (hasLocation && !sameTarget(lat, lon, rangeKm, lat_, lon_, rangeKm_));
    if (moved) {
      has_ = hasLocation;
      lat_ = lat;
      lon_ = lon;
      rangeKm_ = rangeKm;
    }
    return moved;
  }

 private:
  bool has_ = false;
  float lat_ = 0.0f;
  float lon_ = 0.0f;
  int rangeKm_ = 0;
};

// Whether the radar may treat the list on screen as the real sky
// (radarSetHasData()), which allows the message "Geen vliegtuigen in bereik"
// for an empty list. Only with a list for the current place and range
// (`haveList`) and while fetching works: when the last attempt failed, an
// empty radar means "we do not know", not "nothing flies" (issue #14).
inline bool radarHasData(bool haveList, fetchhealth::State state) {
  return haveList && !fetchhealth::isFailure(state);
}

// When to fetch: every kIntervalMs; after a failure the fixed steps of
// kRetryStepsMs (no jitter; honouring
// Retry-After or the quota reset when rate limited); at once for a new
// location or range, but never two requests within kMinGapMs and never while
// rate limited.
constexpr fetchhealth::Policy kPolicy = {kIntervalMs,   kRetryBaseMs,    kRetryCapMs,
                                         kMinGapMs,     kRetryStepsMs,   kRetryStepCount,
                                         kRateLimitNoHintMs};

// The state of an attempt that got no HTTP answer at all: no internet when
// the name of the server could not be looked up, or when another server (the
// weather service) cannot be reached either; otherwise only this server does
// not answer (issue #14).
inline fetchhealth::State noAnswerState(bool dnsFailed, bool otherServerReachable) {
  return dnsFailed || !otherServerReachable ? fetchhealth::State::NoInternet
                                            : fetchhealth::State::Unreachable;
}

class Schedule {
 public:
  bool due(uint32_t now, float lat, float lon, int rangeKm) const {
    return schedule_.due(now, started_ && changed(lat, lon, rangeKm));
  }

  void fetched(uint32_t now, float lat, float lon, int rangeKm, fetchhealth::State result,
               uint32_t waitHintMs = 0, uint32_t random = 0) {
    started_ = true;
    lat_ = lat;
    lon_ = lon;
    rangeKm_ = rangeKm;
    schedule_.fetched(now, result, waitHintMs, random);
  }

  // "Opnieuw" on the radar: fetch again as soon as the server allows.
  void retryNow() { schedule_.retryNow(); }

  // Wi-Fi is back: ask again at once. Returns the state until that attempt
  // ends. Waiting for Wi-Fi was no failed attempt, so the radar shows
  // "Vliegtuigen zoeken" and not "Geen gegevens" (#174), unless the server
  // still wants us to wait.
  fetchhealth::State reconnected(uint32_t now) {
    schedule_.retryNow();
    return schedule_.rateLimited(now) ? fetchhealth::State::RateLimited : fetchhealth::State::Idle;
  }

  uint32_t waitMs() const { return schedule_.waitMs(); }
  uint32_t retryInMs(uint32_t now) const { return schedule_.retryInMs(now); }

 private:
  bool changed(float lat, float lon, int rangeKm) const {
    return !sameTarget(lat, lon, rangeKm, lat_, lon_, rangeKm_);
  }

  fetchhealth::Schedule schedule_{kPolicy};
  bool started_ = false;
  float lat_ = 0.0f;
  float lon_ = 0.0f;
  int rangeKm_ = 0;
};

}  // namespace aircraftfetch
