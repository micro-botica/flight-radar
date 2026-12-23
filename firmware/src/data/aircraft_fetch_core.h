#pragma once

// Pure logic of the aircraft fetch (no hardware, runs on a PC): the adsb.fi
// request and when to fetch again. See docs/decisions.md, "Aircraft data".

#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include <string>

namespace aircraftfetch {

// adsb.fi open data: no key, at most 1 request a second, non-commercial use.
// adsb.lol allows only 500 requests a day without a key (issue #182).
constexpr const char* kHost = "opendata.adsb.fi";
constexpr uint32_t kIntervalMs = 10UL * 1000UL;  // 1 request per 10 s, see decisions
constexpr uint32_t kRetryMs = 30UL * 1000UL;     // after a failure (#14 refines this)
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

// Remembers the place the aircraft on screen belong to. When the active
// profile moves to another place, or loses its location, the aircraft of the
// old place must go at once instead of staying until the next fetch.
class PlaceWatch {
 public:
  // Returns true when (hasLocation, lat, lon) is another place than at the
  // previous call. The first call compares against "no location".
  bool changed(bool hasLocation, float lat, float lon) {
    const bool moved =
        hasLocation != has_ || (hasLocation && !samePlace(lat, lon, lat_, lon_));
    if (moved) {
      has_ = hasLocation;
      lat_ = lat;
      lon_ = lon;
    }
    return moved;
  }

 private:
  bool has_ = false;
  float lat_ = 0.0f;
  float lon_ = 0.0f;
};

// Decides when the next fetch is due: every kIntervalMs, after a failure
// kRetryMs, and at once when the location or the range changes.
class Schedule {
 public:
  bool due(uint32_t now, float lat, float lon, int rangeKm) const {
    if (!started_ || changed(lat, lon, rangeKm)) return true;
    return now - last_ >= wait_;
  }

  void fetched(uint32_t now, float lat, float lon, int rangeKm, bool ok) {
    started_ = true;
    last_ = now;
    lat_ = lat;
    lon_ = lon;
    rangeKm_ = rangeKm;
    wait_ = ok ? kIntervalMs : kRetryMs;
  }

  uint32_t waitMs() const { return wait_; }

 private:
  bool changed(float lat, float lon, int rangeKm) const {
    return !samePlace(lat, lon, lat_, lon_) || rangeKm != rangeKm_;
  }

  bool started_ = false;
  uint32_t last_ = 0;
  uint32_t wait_ = 0;
  float lat_ = 0.0f;
  float lon_ = 0.0f;
  int rangeKm_ = 0;
};

}  // namespace aircraftfetch
