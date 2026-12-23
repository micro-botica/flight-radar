// Location via IP as a fallback (#71) and the "Locatie geschat" rules on the
// radar.
#include <string>

#include "../src/data/ip_location_core.h"
#include "../src/ui/radar_logic.h"
#include "test_check.h"

// Reading the FreeIPAPI answer.
static void testParse() {
  using iplocation::parseResponse;
  float lat = 1.0f, lon = 2.0f;

  // Real answer, 23 December 2026 (IP address replaced).
  const char* ok =
      "{\"ipVersion\":4,\"ipAddress\":\"192.0.2.1\",\"latitude\":52.4385,"
      "\"longitude\":4.82643,\"countryName\":\"The Netherlands\",\"countryCode\":\"NL\","
      "\"capital\":\"Amsterdam\",\"phoneCodes\":[31],\"timeZones\":[\"Europe\\/Amsterdam\"],"
      "\"zipCode\":\"1000\",\"cityName\":\"Zaandam\",\"regionName\":\"North Holland\","
      "\"regionCode\":null,\"continent\":\"Europe\",\"continentCode\":\"EU\","
      "\"currencies\":[\"EUR\"],\"languages\":[\"nl\"],\"asn\":\"64500\","
      "\"asnOrganization\":\"Example B.V.\",\"isProxy\":false}";
  CHECK(parseResponse(ok, lat, lon));
  CHECK(lat > 52.438f && lat < 52.439f);
  CHECK(lon > 4.826f && lon < 4.827f);

  // Whole numbers are numbers too.
  CHECK(parseResponse("{\"latitude\":52,\"longitude\":5}", lat, lon));
  CHECK(lat == 52.0f && lon == 5.0f);

  // Unusable answers leave lat and lon alone.
  lat = 1.0f;
  lon = 2.0f;
  CHECK(!parseResponse("", lat, lon));
  CHECK(!parseResponse("Too Many Requests", lat, lon));
  CHECK(!parseResponse("{\"latitude\":52.4}", lat, lon));
  CHECK(!parseResponse("{\"latitude\":\"52.4\",\"longitude\":\"4.8\"}", lat, lon));
  CHECK(!parseResponse("{\"latitude\":null,\"longitude\":null}", lat, lon));
  CHECK(!parseResponse("{\"latitude\":0,\"longitude\":0}", lat, lon));
  CHECK(!parseResponse("{\"latitude\":95.0,\"longitude\":4.8}", lat, lon));
  CHECK(!parseResponse("{\"latitude\":52.4,\"longitude\":-181}", lat, lon));
  CHECK(lat == 1.0f && lon == 2.0f);
}

// When to ask: once per connection, only while needed, retry after a failure.
static void testLocator() {
  using iplocation::kRetryMs;
  iplocation::Locator l;
  CHECK(!l.has());
  CHECK(!l.shouldFetch(false, true, 0));      // No Wi-Fi
  CHECK(!l.shouldFetch(true, false, 1000));   // Profile has a location
  CHECK(l.shouldFetch(true, true, 2000));     // Needed now
  l.onResult(false, 0.0f, 0.0f, 2000);
  CHECK(!l.has());
  CHECK(!l.shouldFetch(true, true, 2000 + kRetryMs - 1));
  CHECK(l.shouldFetch(true, true, 2000 + kRetryMs));
  l.onResult(true, 52.4f, 4.8f, 2000 + kRetryMs);
  CHECK(l.has());
  CHECK(l.lat() == 52.4f && l.lon() == 4.8f);
  // Once per connection: no new request while connected.
  CHECK(!l.shouldFetch(true, true, 10 * kRetryMs));
  // Lost connection: the estimate stays; a new connection asks again.
  CHECK(!l.shouldFetch(false, true, 10 * kRetryMs + 1));
  CHECK(l.has());
  CHECK(l.shouldFetch(true, true, 10 * kRetryMs + 2));
  // A failure on the new connection keeps the old estimate.
  l.onResult(false, 0.0f, 0.0f, 10 * kRetryMs + 2);
  CHECK(l.has() && l.lat() == 52.4f);
  // A failed attempt on the old connection does not delay the new one.
  CHECK(!l.shouldFetch(false, true, 10 * kRetryMs + 3));
  CHECK(l.shouldFetch(true, true, 10 * kRetryMs + 4));
}

// The postcode location always wins; the estimate is marked as estimated.
static void testChooseHome() {
  using iplocation::chooseHome;
  iplocation::Locator none;
  iplocation::Home h = chooseHome(false, 0.0f, 0.0f, none);
  CHECK(!h.valid && !h.estimated);
  h = chooseHome(true, 52.37f, 4.9f, none);
  CHECK(h.valid && !h.estimated && h.lat == 52.37f && h.lon == 4.9f);

  iplocation::Locator ip;
  CHECK(ip.shouldFetch(true, true, 0));
  ip.onResult(true, 52.0f, 5.0f, 0);
  h = chooseHome(false, 0.0f, 0.0f, ip);
  CHECK(h.valid && h.estimated && h.lat == 52.0f && h.lon == 5.0f);
  h = chooseHome(true, 52.37f, 4.9f, ip);
  CHECK(h.valid && !h.estimated && h.lat == 52.37f && h.lon == 4.9f);
}

static void testNoticeTitle() {
  using iplocation::noticeTitle;
  CHECK(std::string(noticeTitle(false, geocoder::Result::Ok)) == "Geen postcode ingesteld");
  CHECK(std::string(noticeTitle(false, geocoder::Result::NotFound)) == "Geen postcode ingesteld");
  CHECK(std::string(noticeTitle(true, geocoder::Result::NotFound)) == "Postcode niet gevonden");
  CHECK(std::string(noticeTitle(true, geocoder::Result::BadResponse)) ==
        "Postcode nog niet opgezocht");
  CHECK(std::string(noticeTitle(true, geocoder::Result::Ok)) == "Postcode nog niet opgezocht");
}

// Ring labels and the notice card on the radar.
static void testRadarEstimated() {
  CHECK(radarEffectiveLabelMode(RadarLabelMode::Day, false) == RadarLabelMode::Day);
  CHECK(radarEffectiveLabelMode(RadarLabelMode::Night, false) == RadarLabelMode::Night);
  CHECK(radarEffectiveLabelMode(RadarLabelMode::Day, true) == RadarLabelMode::LocationEstimated);
  CHECK(radarEffectiveLabelMode(RadarLabelMode::Night, true) ==
        RadarLabelMode::LocationEstimated);

  CHECK(!radarShowsLocationNotice(false, 0, 0, false));
  CHECK(radarShowsLocationNotice(true, 1000, 1000, false));
  CHECK(radarShowsLocationNotice(true, 1000, 1000 + kRadarLocationNoticeMs - 1, false));
  CHECK(!radarShowsLocationNotice(true, 1000, 1000 + kRadarLocationNoticeMs, false));
  // "Geen vliegtuigen in bereik" sits in the same place and goes first.
  CHECK(!radarShowsLocationNotice(true, 1000, 1000, true));
  // The tick counter wraps around.
  CHECK(radarShowsLocationNotice(true, 0xFFFFFF00u, 0x100u, false));
}

void runLocationTests() {
  testParse();
  testLocator();
  testChooseHome();
  testNoticeTitle();
  testRadarEstimated();
}
