// Aircraft data: JSON parser, fetch, fake source and motion between updates.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/data/aircraft_fetch_core.h"
#include "../src/data/aircraft_motion.h"
#include "../src/data/aircraft_parser.h"
#include "../src/data/fake_aircraft_source.h"
#include "test_check.h"

// Shortened adsb.lol answer around Zaandam (52.4386, 4.8133). The first
// aircraft is real data from the live-data branch; the others cover the
// edge cases: on the ground, no position, missing fields.
static const char kAdsbLol[] = R"json({
  "ac": [
    {"hex": "485778", "type": "adsb_icao", "flight": "KLM930  ", "r": "PH-EXR",
     "t": "E75L", "desc": "EMBRAER ERJ-170-200 (long wing)", "alt_baro": 12650, "alt_geom": 13375, "gs": 338.1,
     "track": 152.9, "true_heading": 158.69, "baro_rate": -1088,
     "geom_rate": -1088, "lat": 52.727646, "lon": 3.797073, "nav_modes":
     ["autopilot", "vnav"], "mlat": [], "seen": 0.0, "dst": 40.867, "dir": 295.5},
    {"hex": "484c5a", "flight": "KLM1038 ", "r": "PH-EXA", "t": "E190",
     "alt_baro": "ground", "true_heading": 89.6, "lat": 52.3086, "lon": 4.7639,
     "ownOp": "KLM Cityhopper"},
    {"hex": "~2a3b4c", "flight": "", "alt_baro": 2300, "gs": 95},
    {"hex": "3c6dd2", "flight": "DLH4AB", "alt_baro": 37000, "gs": 451.2,
     "geom_rate": 64, "track": -0.4, "lat": 52.45, "lon": 4.82}
  ],
  "now": 1765100000000, "total": 4
})json";

static void testAircraftParser() {
  puts("parses adsb.lol JSON into a sorted list of Aircraft");
  static AircraftList list;  // static: too big for a comfortable stack frame
  CHECK(aircraftparser::parse(kAdsbLol, sizeof(kAdsbLol) - 1, 52.4386f, 4.8133f, list) ==
        aircraftparser::Result::Ok);
  CHECK(list.count == 4);
  CHECK(list.total == 4);
  if (list.count != 4) return;

  // Nearest first, the aircraft without a position last.
  const Aircraft& near = list.items[0];
  const Aircraft& ground = list.items[1];
  const Aircraft& klm = list.items[2];
  const Aircraft& noPos = list.items[3];
  CHECK(strcmp(near.callsign, "DLH4AB") == 0);
  CHECK(strcmp(ground.callsign, "KLM1038") == 0);
  CHECK(strcmp(klm.callsign, "KLM930") == 0);  // Trailing spaces removed
  CHECK(!noPos.hasPosition);

  // All fields of a complete aircraft.
  CHECK(strcmp(klm.icao, "485778") == 0);
  CHECK(strcmp(klm.registration, "PH-EXR") == 0);
  CHECK(strcmp(klm.type, "E75L") == 0);
  CHECK(strcmp(klm.typeName, "Embraer ERJ-170-200") == 0);  // No brackets, title case
  CHECK(klm.airline[0] == '\0');  // No ownOp in the answer
  CHECK(klm.altitudeFt == 12650);
  CHECK(klm.groundSpeedKt == 338);
  CHECK(klm.trackDeg == 153);
  CHECK(klm.verticalRateFpm == -1088);
  CHECK(klm.trend == VerticalTrend::Descending);
  CHECK(klm.hasPosition && !klm.onGround);
  CHECK(fabsf(klm.distanceKm - 40.867f * 1.852f) < 1.0f);  // dst is in nautical miles
  CHECK(klm.bearingDeg >= 294 && klm.bearingDeg <= 297);   // dir is 295.5

  // On the ground: no altitude, nose direction as track, operator name.
  CHECK(ground.onGround);
  CHECK(ground.altitudeFt == 0);
  CHECK(ground.groundSpeedKt == 0);
  CHECK(ground.trackDeg == 90);
  CHECK(strcmp(ground.airline, "KLM Cityhopper") == 0);
  CHECK(strcmp(ground.icao, "484C5A") == 0);  // Upper case

  // No position: '~' dropped from the address, empty callsign.
  CHECK(strcmp(noPos.icao, "2A3B4C") == 0);
  CHECK(noPos.callsign[0] == '\0');
  CHECK(noPos.registration[0] == '\0');
  CHECK(noPos.altitudeFt == 2300);
  CHECK(noPos.distanceKm == 0.0f);

  // geom_rate when baro_rate is missing, small rate counts as level,
  // a track just below 0 wraps to 0.
  CHECK(near.verticalRateFpm == 64);
  CHECK(near.trend == VerticalTrend::Level);
  CHECK(near.trackDeg == 0);
  CHECK(near.distanceKm < 2.0f);
}

static void testAircraftParserSourcesAndErrors() {
  puts("aircraft parser: adsb.fi list name, empty list and errors");
  static AircraftList list;
  const char fi[] =
      R"({"aircraft":[{"hex":"4ca7b3","flight":"RYR72HA ","t":"B38M",)"
      R"("desc":"BOEING 737 MAX 8","alt_baro":37000,"lat":52.5,"lon":4.9}]})";
  CHECK(aircraftparser::parse(fi, sizeof(fi) - 1, 52.4386f, 4.8133f, list) ==
        aircraftparser::Result::Ok);
  CHECK(list.count == 1);
  CHECK(strcmp(list.items[0].callsign, "RYR72HA") == 0);
  CHECK(strcmp(list.items[0].type, "B38M") == 0);
  CHECK(strcmp(list.items[0].typeName, "Boeing 737 MAX 8") == 0);

  // A long type name is cut at a space, mixed case stays as it is.
  const char longName[] =
      R"({"aircraft":[{"hex":"4ca7b4","desc":"DE HAVILLAND CANADA DHC-8-400 Dash 8"},)"
      R"({"hex":"4ca7b5","desc":"BOEING 787-9 Dreamliner"},{"hex":"4ca7b6"}]})";
  CHECK(aircraftparser::parse(longName, sizeof(longName) - 1, 52.0f, 4.0f, list) ==
        aircraftparser::Result::Ok);
  CHECK(list.count == 3);
  if (list.count == 3) {
    CHECK(strcmp(list.items[0].typeName, "DE Havilland Canada") == 0);
    CHECK(strcmp(list.items[1].typeName, "Boeing 787-9 Dreamliner") == 0);
    CHECK(list.items[2].typeName[0] == '\0');
  }

  const char empty[] = R"({"ac":[],"total":0})";
  CHECK(aircraftparser::parse(empty, sizeof(empty) - 1, 52.0f, 4.0f, list) ==
        aircraftparser::Result::Ok);
  CHECK(list.count == 0);

  const char noList[] = R"({"msg":"No error","now":1765100000000})";
  CHECK(aircraftparser::parse(noList, sizeof(noList) - 1, 52.0f, 4.0f, list) ==
        aircraftparser::Result::NoList);
  CHECK(list.count == 0);

  const char broken[] = R"({"ac":[{"hex":"485778",)";
  CHECK(aircraftparser::parse(broken, sizeof(broken) - 1, 52.0f, 4.0f, list) ==
        aircraftparser::Result::BadJson);
  CHECK(list.count == 0);
  CHECK(aircraftparser::parse("", 0, 52.0f, 4.0f, list) == aircraftparser::Result::BadJson);
}

static void testAircraftParserKeepsNearest() {
  puts("aircraft parser keeps the nearest aircraft when the list is full");
  // kMaxAircraft + 6 aircraft, each 0.01 degree further north than the last,
  // in reverse order so the nearest come last in the answer.
  std::string json = "{\"ac\":[";
  const int n = static_cast<int>(kMaxAircraft) + 6;
  for (int i = n - 1; i >= 0; i--) {
    char item[96];
    snprintf(item, sizeof(item), "{\"hex\":\"%06x\",\"lat\":%.4f,\"lon\":4.0}%s", i,
             52.0 + 0.01 * (i + 1), i > 0 ? "," : "");
    json += item;
  }
  json += "]}";
  static AircraftList list;
  CHECK(aircraftparser::parse(json.c_str(), json.size(), 52.0f, 4.0f, list) ==
        aircraftparser::Result::Ok);
  CHECK(list.total == static_cast<size_t>(n));
  CHECK(list.count == kMaxAircraft);
  CHECK(strcmp(list.items[0].icao, "000000") == 0);
  bool sorted = true;
  for (size_t i = 1; i < list.count; i++) {
    if (list.items[i].distanceKm < list.items[i - 1].distanceKm) sorted = false;
  }
  CHECK(sorted);
  // The farthest kept one is number kMaxAircraft - 1; the 6 beyond it are dropped.
  char want[8];
  snprintf(want, sizeof(want), "%06X", static_cast<unsigned>(kMaxAircraft - 1));
  CHECK(strcmp(list.items[kMaxAircraft - 1].icao, want) == 0);
}

static void testAircraftFetch() {
  puts("aircraft fetch: request path, radius and schedule");
  using namespace aircraftfetch;
  // Radius in nautical miles, rounded up so the whole radar is covered.
  CHECK(radiusNm(20) == 11);
  CHECK(radiusNm(40) == 22);
  CHECK(radiusNm(80) == 44);
  CHECK(radiusNm(0) == 1);
  CHECK(radiusNm(1000) == 250);
  CHECK(requestPath(52.4386f, 4.8133f, 40) == "/api/v2/lat/52.4386/lon/4.8133/dist/22");
  CHECK(requestPath(-33.9f, 151.2f, 20) == "/api/v2/lat/-33.9000/lon/151.2000/dist/11");

  using fetchhealth::State;
  Schedule s;
  CHECK(s.due(0, 52.4f, 4.8f, 40));  // First fetch right away
  s.fetched(1000, 52.4f, 4.8f, 40, State::Ok);
  CHECK(!s.due(1000 + kIntervalMs - 1, 52.4f, 4.8f, 40));
  CHECK(s.due(1000 + kIntervalMs, 52.4f, 4.8f, 40));
  CHECK(!s.due(2000, 52.4f, 4.8f, 80));    // New range, but within kMinGapMs
  CHECK(s.due(1000 + kMinGapMs, 52.4f, 4.8f, 80));  // New range: at once
  CHECK(s.due(1000 + kMinGapMs, 52.5f, 4.8f, 40));  // New place: at once
  CHECK(!s.due(5000, 52.405f, 4.8f, 40));  // Same postcode, rounding
  s.fetched(5000, 52.4f, 4.8f, 40, State::Unreachable);
  CHECK(s.waitMs() == kRetryBaseMs);
  CHECK(!s.due(5000 + kRetryBaseMs - 1, 52.4f, 4.8f, 40));
  CHECK(s.due(5000 + kRetryBaseMs, 52.4f, 4.8f, 40));
  CHECK(s.retryInMs(5000 + 4000) == kRetryBaseMs - 4000);
  s.fetched(20000, 52.4f, 4.8f, 40, State::ServerError);
  CHECK(s.waitMs() == 30000);  // Second step (style guide version 6)
  // Rate limited: a new place does not get around the wait.
  s.fetched(30000, 52.4f, 4.8f, 40, State::RateLimited, 120000);
  CHECK(s.waitMs() == 120000);
  CHECK(!s.due(30000 + kMinGapMs, 52.5f, 4.8f, 40));
  CHECK(s.due(30000 + 120000, 52.5f, 4.8f, 40));
  // millis() wraps after 49 days: the difference still works.
  s.fetched(0xFFFFF000u, 52.4f, 4.8f, 40, State::Ok);
  CHECK(!s.due(0x00000100u, 52.4f, 4.8f, 40));
  CHECK(s.due(0xFFFFF000u + kIntervalMs, 52.4f, 4.8f, 40));

  // Retries: 10 s, 30 s, 60 s and then every 2 minutes, without jitter;
  // a success starts again at 10 s.
  {
    Schedule r;
    uint32_t t = 0;
    const uint32_t expected[] = {10000, 30000, 60000, 120000, 120000, 120000};
    for (uint32_t want : expected) {
      r.fetched(t, 52.4f, 4.8f, 40, State::Unreachable, 0, 0xFFFFFFFFu);
      CHECK(r.waitMs() == want);
      t += r.waitMs();
    }
    r.fetched(t, 52.4f, 4.8f, 40, State::Ok);
    CHECK(r.waitMs() == kIntervalMs);
    r.fetched(t + kIntervalMs, 52.4f, 4.8f, 40, State::BadData, 0, 12345);
    CHECK(r.waitMs() == 10000);
    // 429 without Retry-After waits 2 minutes (style guide version 6), with
    // Retry-After what the server asks, but never shorter than a minute or
    // the retry step.
    r.fetched(t + 30000, 52.4f, 4.8f, 40, State::RateLimited, 0, 0);  // Step 2: 30 s
    CHECK(r.waitMs() == kRateLimitNoHintMs);
    CHECK(r.waitMs() == 120000);
    r.fetched(t + 200000, 52.4f, 4.8f, 40, State::RateLimited, 90000, 0);  // Step 3: 60 s
    CHECK(r.waitMs() == 90000);
    r.fetched(t + 400000, 52.4f, 4.8f, 40, State::Ok);
    r.fetched(t + 410000, 52.4f, 4.8f, 40, State::RateLimited, 5000, 0);  // Step 1: 10 s
    CHECK(r.waitMs() == fetchhealth::kRateLimitMinMs);
  }

  // "Opnieuw": the next attempt starts at once, but not within kMinGapMs of
  // the previous one and not while rate limited.
  {
    Schedule r;
    r.retryNow();  // Before the first request: nothing to do
    CHECK(r.due(0, 52.4f, 4.8f, 40));
    r.fetched(1000, 52.4f, 4.8f, 40, State::Unreachable);
    r.fetched(11000, 52.4f, 4.8f, 40, State::Unreachable);  // Now 30 s
    CHECK(!r.due(12000, 52.4f, 4.8f, 40));
    CHECK(r.retryInMs(12000) == 29000);
    r.retryNow();
    CHECK(r.retryInMs(12000) == 1000);  // Rest of kMinGapMs
    CHECK(!r.due(12000, 52.4f, 4.8f, 40));
    CHECK(r.due(11000 + kMinGapMs, 52.4f, 4.8f, 40));
    r.fetched(14000, 52.4f, 4.8f, 40, State::Unreachable);  // Failed again: 60 s
    CHECK(r.waitMs() == 60000);
    CHECK(!r.due(14000 + kMinGapMs, 52.4f, 4.8f, 40));  // The retry was used
    r.fetched(80000, 52.4f, 4.8f, 40, State::RateLimited, 0, 0);
    r.retryNow();
    CHECK(!r.due(80000 + kMinGapMs, 52.4f, 4.8f, 40));
    CHECK(r.retryInMs(80000 + kMinGapMs) == 120000 - kMinGapMs);
  }

  // Wi-Fi back: ask again at once, unless the server asked us to wait.
  {
    using fetchhealth::State;
    Schedule s;
    CHECK(s.reconnected(500) == State::Idle);  // First start
    CHECK(s.due(500, 52.4f, 4.8f, 40));
    s.fetched(1000, 52.4f, 4.8f, 40, State::Unreachable);
    CHECK(s.reconnected(4000) == State::Idle);
    CHECK(s.due(4000, 52.4f, 4.8f, 40));
    s.fetched(5000, 52.4f, 4.8f, 40, State::RateLimited, 0, 0);
    CHECK(s.reconnected(8000) == State::RateLimited);
    CHECK(!s.due(8000, 52.4f, 4.8f, 40));
    CHECK(s.reconnected(5000 + kRateLimitNoHintMs) == State::Idle);  // The wait is over
  }

  // No HTTP answer: no internet when the name could not be looked up or the
  // weather service cannot be reached either.
  CHECK(noAnswerState(true, true) == State::NoInternet);
  CHECK(noAnswerState(false, false) == State::NoInternet);
  CHECK(noAnswerState(false, true) == State::Unreachable);

  // The radar may say "Geen vliegtuigen in bereik" only with a list and
  // while fetching works.
  CHECK(radarHasData(true, State::Ok));
  CHECK(!radarHasData(false, State::Ok));
  CHECK(!radarHasData(true, State::NoNetwork));
  CHECK(!radarHasData(true, State::RateLimited));
  CHECK(!radarHasData(true, State::BadData));
  CHECK(!radarHasData(true, State::NoInternet));
  CHECK(radarHasData(true, State::Idle));

  // Same place within about 1 km (rounding of the same postcode).
  CHECK(samePlace(52.4f, 4.8f, 52.405f, 4.795f));
  CHECK(!samePlace(52.4f, 4.8f, 52.5f, 4.8f));
  CHECK(!samePlace(52.4f, 4.8f, 52.4f, 4.9f));
}

static void testAircraftPlaceWatch() {
  puts("aircraft of the old place are cleared when the place changes");
  using namespace aircraftfetch;
  PlaceWatch w;
  CHECK(!w.changed(false, 0.0f, 0.0f, 40));         // Still no location: nothing to clear
  CHECK(w.changed(true, 52.44f, 4.81f, 40));        // First location
  CHECK(!w.changed(true, 52.44f, 4.81f, 40));       // Same place: keep the aircraft
  CHECK(!w.changed(true, 52.445f, 4.805f, 40));     // Rounding of the same postcode
  CHECK(w.changed(true, 52.49f, 4.66f, 40));        // Other profile, other place: clear
  CHECK(!w.changed(true, 52.49f, 4.66f, 40));       // Only once
  CHECK(w.changed(false, 0.0f, 0.0f, 40));          // Profile without location: clear
  CHECK(w.changed(true, 52.49f, 4.66f, 40));        // Location back: clear (still empty)
  CHECK(w.changed(true, 52.49f, 4.66f, 80));        // Same place, other range: clear
  CHECK(!w.changed(true, 52.49f, 4.66f, 80));       // Only once

  // A list for another range is not for this radar.
  CHECK(sameTarget(52.4f, 4.8f, 40, 52.405f, 4.795f, 40));
  CHECK(!sameTarget(52.4f, 4.8f, 40, 52.4f, 4.8f, 80));
  CHECK(!sameTarget(52.4f, 4.8f, 40, 52.5f, 4.8f, 40));
}

static void testFakeAircraftSource() {
  puts("fake aircraft source plays back the recording");
  // Every frame of the recording parses into a non-empty list.
  static AircraftList list;
  for (int i = 0; i < recording::kFrameCount; i++) {
    const char* json = recording::kFrames[i];
    CHECK(aircraftparser::parse(json, strlen(json), recording::kLat, recording::kLon, list) ==
          aircraftparser::Result::Ok);
    CHECK(list.count > 0);
  }

  FakeAircraftSource fake;
  static AircraftList first;
  CHECK(fake.failedFrame() == -1);
  CHECK(fake.update(1000, FakeAircraftSource::kLat, FakeAircraftSource::kLon, first));
  CHECK(fake.frame() == 0);
  CHECK(fake.failedFrame() == -1);  // Parsed fine, nothing to log
  CHECK(first.count > 0);
  // Recorded aircraft fall inside the radar around the recording center.
  int inRange = 0;
  for (size_t i = 0; i < first.count; i++) {
    if (first.items[i].hasPosition && first.items[i].distanceKm <= 80.0f) inRange++;
  }
  CHECK(inRange > 0);

  CHECK(!fake.update(1000 + recording::kIntervalMs - 1, recording::kLat, recording::kLon, list));
  CHECK(fake.update(1000 + recording::kIntervalMs, recording::kLat, recording::kLon, list));
  CHECK(fake.frame() == 1);

  // The aircraft move between frames: at least one aircraft of frame 0 is
  // found in frame 1 at a different place (parked ones stay put).
  bool moved = false;
  for (size_t i = 0; i < list.count && !moved; i++) {
    for (size_t j = 0; j < first.count; j++) {
      if (strcmp(list.items[i].icao, first.items[j].icao) == 0 &&
          (list.items[i].lat != first.items[j].lat || list.items[i].lon != first.items[j].lon)) {
        moved = true;
      }
    }
  }
  CHECK(moved);

  // After the last frame it starts again at the first.
  uint32_t now = 1000 + recording::kIntervalMs;
  for (int i = 2; i <= recording::kFrameCount; i++) {
    now += recording::kIntervalMs;
    CHECK(fake.update(now, recording::kLat, recording::kLon, list));
  }
  CHECK(fake.frame() == 0);
}

static void testAircraftMotion() {
  puts("aircraft move along their track between updates");
  // 360 kt is 666.72 km/h: 11.1 km per minute.
  Aircraft a = {};
  a.hasPosition = true;
  a.lat = 52.0f;
  a.lon = 4.0f;
  a.groundSpeedKt = 360;
  a.trackDeg = 0;  // North
  aircraftAdvance(a, 60.0f);
  aircraftDerive(a, 52.0f, 4.0f);
  CHECK(fabsf(a.distanceKm - 11.11f) < 0.1f);
  CHECK(a.bearingDeg == 0 || a.bearingDeg == 359);
  CHECK(a.lon == 4.0f);

  a.lat = 52.0f;
  a.lon = 4.0f;
  a.trackDeg = 90;  // East: same distance, bearing 90
  aircraftAdvance(a, 60.0f);
  aircraftDerive(a, 52.0f, 4.0f);
  CHECK(fabsf(a.distanceKm - 11.11f) < 0.1f);
  CHECK(a.bearingDeg >= 89 && a.bearingDeg <= 90);

  a.lat = 52.0f;
  a.lon = 4.0f;
  a.trackDeg = 225;  // South-west
  aircraftAdvance(a, 30.0f);
  aircraftDerive(a, 52.0f, 4.0f);
  CHECK(fabsf(a.distanceKm - 5.56f) < 0.1f);
  CHECK(a.bearingDeg >= 224 && a.bearingDeg <= 226);

  // Standing still, no position or no time: nothing moves.
  Aircraft still = a;
  still.groundSpeedKt = 0;
  aircraftAdvance(still, 60.0f);
  CHECK(still.lat == a.lat && still.lon == a.lon);
  Aircraft noPos = a;
  noPos.hasPosition = false;
  aircraftAdvance(noPos, 60.0f);
  CHECK(noPos.lat == a.lat);
  Aircraft noTime = a;
  aircraftAdvance(noTime, 0.0f);
  CHECK(noTime.lat == a.lat);

  // Sorting: nearest first, no position last.
  Aircraft list[4] = {};
  list[0].hasPosition = true;
  list[0].distanceKm = 30.0f;
  list[1].hasPosition = false;
  list[2].hasPosition = true;
  list[2].distanceKm = 5.0f;
  list[3].hasPosition = true;
  list[3].distanceKm = 12.0f;
  aircraftSortByDistance(list, 4);
  CHECK(list[0].distanceKm == 5.0f && list[1].distanceKm == 12.0f);
  CHECK(list[2].distanceKm == 30.0f && !list[3].hasPosition);
}

void runAircraftTests() {
  testAircraftParser();
  testAircraftParserSourcesAndErrors();
  testAircraftParserKeepsNearest();
  testAircraftFetch();
  testAircraftPlaceWatch();
  testFakeAircraftSource();
  testAircraftMotion();
}
