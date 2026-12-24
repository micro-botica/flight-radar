// Detail card (issue #20): airline names, the texts on the card, paging and
// which aircraft a tap on the radar picks.
#include <stdio.h>
#include <string.h>

#include "../src/model/airlines.h"
#include "../src/ui/detail_logic.h"
#include "test_check.h"

static Aircraft detailTestAircraft(const char* icao, const char* callsign) {
  Aircraft a = {};
  snprintf(a.icao, sizeof(a.icao), "%s", icao);
  snprintf(a.callsign, sizeof(a.callsign), "%s", callsign);
  a.hasPosition = true;
  return a;
}

static void testAirlineNames() {
  puts("detail: airline name from the callsign");
  CHECK(strcmp(airlineName("KLM1683"), "KLM Royal Dutch Airlines") == 0);
  CHECK(strcmp(airlineName("TRA6012"), "Transavia") == 0);
  CHECK(strcmp(airlineName("EZY45TR"), "easyJet") == 0);
  CHECK(strcmp(airlineName("RYR72HA"), "Ryanair") == 0);
  CHECK(strcmp(airlineName("DLH4AB"), "Lufthansa") == 0);
  CHECK(strcmp(airlineName("BAW432"), "British Airways") == 0);
  CHECK(strcmp(airlineName("AFR1240"), "Air France") == 0);
  CHECK(airlineName("XYZ123") == nullptr);  // Unknown code
  CHECK(airlineName("PHABC") == nullptr);   // Registration, no digit after the code
  CHECK(airlineName("KLM") == nullptr);
  CHECK(airlineName("klm1683") == nullptr);
  CHECK(airlineName("") == nullptr);
  CHECK(airlineName(nullptr) == nullptr);

  // The table stays sorted and every code is three capitals.
  for (int i = 0; i < kAirlineCount; i++) {
    CHECK(strlen(kAirlines[i].code) == 3);
    if (i > 0) CHECK(strcmp(kAirlines[i - 1].code, kAirlines[i].code) < 0);
  }
}

static void testDetailCompass() {
  puts("detail: compass names in eight steps");
  CHECK(strcmp(detailCompassName(0), "Noord") == 0);
  CHECK(strcmp(detailCompassName(22), "Noord") == 0);
  CHECK(strcmp(detailCompassName(23), "Noordoost") == 0);
  CHECK(strcmp(detailCompassName(40), "Noordoost") == 0);
  CHECK(strcmp(detailCompassName(90), "Oost") == 0);
  CHECK(strcmp(detailCompassName(180), "Zuid") == 0);
  CHECK(strcmp(detailCompassName(225), "Zuidwest") == 0);
  CHECK(strcmp(detailCompassName(270), "West") == 0);
  CHECK(strcmp(detailCompassName(337), "Noordwest") == 0);
  CHECK(strcmp(detailCompassName(338), "Noord") == 0);
  CHECK(strcmp(detailCompassName(359), "Noord") == 0);
  CHECK(strcmp(detailCompassName(-45), "Noordwest") == 0);
}

static void testDetailTexts() {
  puts("detail: texts of the card as in the design");
  // The design: KLM1683, Boeing 737-800, PH-BXA, 800 m descending, 157 kt,
  // 14 km to the south west, flying north east (40 degrees).
  Aircraft a = detailTestAircraft("484A12", "KLM1683");
  snprintf(a.registration, sizeof(a.registration), "PH-BXA");
  snprintf(a.type, sizeof(a.type), "B738");
  snprintf(a.typeName, sizeof(a.typeName), "Boeing 737-800");
  a.altitudeFt = 2625;  // 800 m
  a.verticalRateFpm = -700;
  a.trend = VerticalTrend::Descending;
  a.groundSpeedKt = 157;
  a.distanceKm = 14.2f;
  a.bearingDeg = 225;
  a.trackDeg = 40;

  DetailTexts t;
  detailTextsFor(a, t);
  CHECK(strcmp(t.callsign, "KLM1683") == 0);
  CHECK(strcmp(t.airline, "KLM Royal Dutch Airlines") == 0);
  CHECK(strcmp(t.subtitle, "Boeing 737-800 \xC2\xB7 PH-BXA") == 0);
  CHECK(strcmp(t.altitude, "800") == 0);
  CHECK(strcmp(t.trend, "Dalend") == 0);
  CHECK(t.trendColored);
  CHECK(strcmp(t.speed, "291") == 0);  // 157 kt is 290.8 km/h
  CHECK(strcmp(t.knots, "157 knopen") == 0);
  CHECK(strcmp(t.distance, "14") == 0);
  CHECK(strcmp(t.distanceDirection, "Zuidwest") == 0);
  CHECK(strcmp(t.track, "40\xC2\xB0") == 0);
  CHECK(strcmp(t.trackDirection, "Noordoost") == 0);
  CHECK(t.trackDeg == 40);
  CHECK(t.band == 0);  // Below 1 km: orange

  // Higher, climbing, close by: thousands point and a decimal comma.
  a.altitudeFt = 5250;  // 1.600 m
  a.trend = VerticalTrend::Climbing;
  a.distanceKm = 4.5f;
  detailTextsFor(a, t);
  CHECK(strcmp(t.altitude, "1.600") == 0);
  CHECK(strcmp(t.trend, "Stijgend") == 0);
  CHECK(strcmp(t.distance, "4,5") == 0);
  CHECK(t.band == 1);

  // Level flight is not colored.
  a.trend = VerticalTrend::Level;
  detailTextsFor(a, t);
  CHECK(strcmp(t.trend, "Horizontaal") == 0);
  CHECK(!t.trendColored);
}

static void testDetailTextsMissing() {
  puts("detail: missing fields are left out tidily");
  // No type name: the ICAO type code. No registration: only the type.
  Aircraft a = detailTestAircraft("3C6DD2", "DLH4AB");
  snprintf(a.type, sizeof(a.type), "A320");
  DetailTexts t;
  detailTextsFor(a, t);
  CHECK(strcmp(t.subtitle, "A320") == 0);
  CHECK(strcmp(t.airline, "Lufthansa") == 0);

  // Only a registration.
  Aircraft b = detailTestAircraft("484C5A", "");
  snprintf(b.registration, sizeof(b.registration), "PH-ABC");
  detailTextsFor(b, t);
  CHECK(strcmp(t.callsign, "PH-ABC") == 0);
  CHECK(strcmp(t.subtitle, "PH-ABC") == 0);
  CHECK(t.airline[0] == '\0');

  // Nothing but the address: no airline and no subtitle.
  Aircraft c = detailTestAircraft("2A3B4C", "");
  detailTextsFor(c, t);
  CHECK(strcmp(t.callsign, "2A3B4C") == 0);
  CHECK(t.subtitle[0] == '\0');
  CHECK(t.airline[0] == '\0');
  CHECK(strcmp(t.speed, "0") == 0);

  // Unknown airline code: the operator from the data, if any.
  Aircraft d = detailTestAircraft("4CA7B3", "XYZ123");
  detailTextsFor(d, t);
  CHECK(t.airline[0] == '\0');
  snprintf(d.airline, sizeof(d.airline), "Some Operator");
  detailTextsFor(d, t);
  CHECK(strcmp(t.airline, "Some Operator") == 0);
}

static void testDetailPaging() {
  puts("detail: paging, position text and following by ICAO address");
  char text[32];
  detailFormatPosition(0, 3, text, sizeof(text));
  CHECK(strcmp(text, "1 van 3 \xC2\xB7 dichtstbij") == 0);
  detailFormatPosition(1, 3, text, sizeof(text));
  CHECK(strcmp(text, "2 van 3") == 0);

  CHECK(detailPageIndex(0, 3, 1) == 1);
  CHECK(detailPageIndex(2, 3, 1) == 0);   // Round at the end
  CHECK(detailPageIndex(0, 3, -1) == 2);  // And at the start
  CHECK(detailPageIndex(0, 1, 1) == 0);
  CHECK(detailPageIndex(0, 0, 1) == 0);

  const Aircraft list[3] = {detailTestAircraft("AAAAAA", "A1"), detailTestAircraft("BBBBBB", "B1"),
                            detailTestAircraft("CCCCCC", "C1")};
  CHECK(detailFindIndex(list, 3, "BBBBBB") == 1);
  CHECK(detailFindIndex(list, 3, "DDDDDD") == -1);  // Gone: the card closes
  CHECK(detailFindIndex(list, 3, "") == -1);
  CHECK(detailFindIndex(list, 0, "AAAAAA") == -1);
}

static void testDetailPickNearest() {
  puts("detail: a tap picks the nearest aircraft where touch areas overlap");
  const int xs[3] = {100, 120, 300};
  const int ys[3] = {100, 100, 300};
  CHECK(detailPickNearest(xs, ys, 3, 104, 100, 24) == 0);
  CHECK(detailPickNearest(xs, ys, 3, 116, 102, 24) == 1);  // Both hit, 1 is nearer
  CHECK(detailPickNearest(xs, ys, 3, 300, 324, 24) == 2);  // Edge of the touch area
  CHECK(detailPickNearest(xs, ys, 3, 300, 325, 24) == -1);
  CHECK(detailPickNearest(xs, ys, 3, 200, 200, 24) == -1);
  CHECK(detailPickNearest(xs, ys, 0, 100, 100, 24) == -1);
}

static void testDetailLayout() {
  puts("detail: tiles and buttons inside the round screen");
  CHECK(kDetailTileX * 2 + 2 * kDetailTileWidth + kDetailTileGap == 480);
  CHECK(kDetailTileWidth == 153 && kDetailTileHeight == 92 && kDetailTileGap == 10);
  CHECK(kDetailTileX == 82 && kDetailTileY == 192);
  // The far corner of each page button keeps 10 px from the round edge.
  const int dx = 240 - kDetailPageButtonX;
  const int dy = 240 - kDetailPageButtonY;
  CHECK(dx * dx + dy * dy <= 230 * 230);
  const int dyBottom = kDetailPageButtonY + 48 - 240;
  CHECK(dx * dx + dyBottom * dyBottom <= 230 * 230);
}

void runDetailTests() {
  testAirlineNames();
  testDetailCompass();
  testDetailTexts();
  testDetailTextsMissing();
  testDetailPaging();
  testDetailPickNearest();
  testDetailLayout();
}
