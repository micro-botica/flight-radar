#pragma once

// Pure logic of the location via IP (issue #71, no hardware, runs on a PC):
// reading the answer of the IP geolocation service, deciding when to ask it
// and choosing between a profile location and the estimate.
//
// Service: FreeIPAPI, https://free.freeipapi.com/api/v1/json/ (no key, HTTPS,
// free for commercial and non-commercial use, 60 requests per minute). It
// answers with the position of the public IP address of the network, which is
// only an estimate (city level). We ask once per Wi-Fi connection and only
// while no profile has a real location, so the limit is never near.

#include <ArduinoJson.h>
#include <stdint.h>

#include <string>

#include "data/geocoder_core.h"

namespace iplocation {

constexpr const char* kHost = "free.freeipapi.com";
// Without an IP address in the path, the service looks up the caller.
constexpr const char* kPath = "/api/v1/json/";
// After a failed attempt, wait this long before asking again.
constexpr uint32_t kRetryMs = 5UL * 60UL * 1000UL;

// Reads "latitude" and "longitude" from the answer. False when the answer is
// not JSON, a field is missing or not a number, the position is out of range,
// or it is 0, 0 (what such services send when they do not know the address).
inline bool parseResponse(const std::string& json, float& lat, float& lon) {
  JsonDocument doc;
  if (deserializeJson(doc, json) != DeserializationError::Ok) return false;
  JsonVariantConst la = doc["latitude"];
  JsonVariantConst lo = doc["longitude"];
  if (!la.is<float>() || !lo.is<float>()) return false;
  const float y = la.as<float>();
  const float x = lo.as<float>();
  if (!(y >= -90.0f && y <= 90.0f && x >= -180.0f && x <= 180.0f)) return false;
  if (y == 0.0f && x == 0.0f) return false;
  lat = y;
  lon = x;
  return true;
}

// Decides when to ask the service and keeps the last estimate.
//
// Asks once per Wi-Fi connection, and only while the estimate is needed (no
// profile with a real location). A failed attempt is retried after kRetryMs.
// The estimate is kept across a lost connection; a new connection asks again,
// because it may be another network in another place.
class Locator {
 public:
  bool shouldFetch(bool connected, bool needed, uint32_t nowMs) {
    if (!connected) {
      wasConnected_ = false;
      return false;
    }
    if (!wasConnected_) {
      wasConnected_ = true;
      doneThisConnection_ = false;
      failedAt_ = 0;
      failed_ = false;
    }
    if (!needed || doneThisConnection_) return false;
    return !failed_ || nowMs - failedAt_ >= kRetryMs;
  }

  // Result of the fetch that shouldFetch() asked for.
  void onResult(bool ok, float lat, float lon, uint32_t nowMs) {
    if (ok) {
      has_ = true;
      lat_ = lat;
      lon_ = lon;
      doneThisConnection_ = true;
      failed_ = false;
    } else {
      failed_ = true;
      failedAt_ = nowMs;
    }
  }

  bool has() const { return has_; }
  float lat() const { return lat_; }
  float lon() const { return lon_; }

 private:
  bool has_ = false;
  float lat_ = 0.0f;
  float lon_ = 0.0f;
  bool wasConnected_ = false;
  bool doneThisConnection_ = false;
  bool failed_ = false;
  uint32_t failedAt_ = 0;
};

// The place the radar and the weather are centered on.
struct Home {
  bool valid = false;      // false: no location at all yet
  float lat = 0.0f;
  float lon = 0.0f;
  bool estimated = false;  // true: from the IP address, not from a postcode
};

// The profile location always wins. The estimate is only used while there is
// no profile location, and it is never written into a profile.
inline Home chooseHome(bool profileHasLocation, float profileLat, float profileLon,
                       const Locator& locator) {
  Home h;
  if (profileHasLocation) {
    h.valid = true;
    h.lat = profileLat;
    h.lon = profileLon;
  } else if (locator.has()) {
    h.valid = true;
    h.lat = locator.lat();
    h.lon = locator.lon();
    h.estimated = true;
  }
  return h;
}

// Why the location is estimated, for the title of the notice on the radar.
// `lastLookup` is the result of the last postcode lookup of the active
// profile, Ok when none was done yet.
inline const char* noticeTitle(bool hasPostcode, geocoder::Result lastLookup) {
  if (!hasPostcode) return "Geen postcode ingesteld";
  if (lastLookup == geocoder::Result::NotFound) return "Postcode niet gevonden";
  return "Postcode nog niet opgezocht";
}

}  // namespace iplocation
