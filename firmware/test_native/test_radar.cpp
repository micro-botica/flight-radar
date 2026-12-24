// Radar screen: rings, projection, altitude colors, aircraft placement and sweep.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/data/fake_busy_sky.h"
#include "../src/ui/altitude_band.h"
#include "../src/ui/clock_logic.h"
#include "../src/ui/radar_edge_logic.h"
#include "../src/ui/radar_logic.h"
#include "../src/ui/radar_notice_logic.h"
#include "../src/ui/sweep_logic.h"
#include "test_check.h"

static void testRadarRings() {
  puts("radar ring distances and labels follow the range");
  CHECK(radarRingKm(40, 0) == 10);
  CHECK(radarRingKm(40, 3) == 40);
  CHECK(radarRingKm(20, 1) == 10);
  CHECK(radarRingKm(80, 2) == 60);
  char text[12];
  const char* want40[] = {"", "20", "30", "40 km"};
  const char* want20[] = {"", "10", "15", "20 km"};
  const char* want80[] = {"", "40", "60", "80 km"};
  for (int i = 0; i < kRadarRingCount; i++) {
    radarRingLabel(40, i, text, sizeof(text));
    CHECK(strcmp(text, want40[i]) == 0);
    radarRingLabel(20, i, text, sizeof(text));
    CHECK(strcmp(text, want20[i]) == 0);
    radarRingLabel(80, i, text, sizeof(text));
    CHECK(strcmp(text, want80[i]) == 0);
  }
  radarRingLabel(40, 4, text, sizeof(text));
  CHECK(text[0] == '\0');
}

static void testRadarRingLabelLayout() {
  puts("radar ring labels: positions, visibility per mode and callsign obstacles");
  CHECK(radarRingLabelTopY(90) == 154);   // "20"
  CHECK(radarRingLabelTopY(135) == 109);  // "30"
  CHECK(radarRingLabelTopY(180) == 64);   // "40 km"

  for (RadarLabelMode m : {RadarLabelMode::Day, RadarLabelMode::Night, RadarLabelMode::LocationEstimated}) {
    CHECK(!radarRingLabelVisible(0, m));  // 10 km ring never has a label
    CHECK(!radarRingLabelVisible(4, m));
    CHECK(radarRingLabelVisible(1, m));   // "20" is always shown
  }
  CHECK(radarRingLabelVisible(2, RadarLabelMode::Day));
  CHECK(radarRingLabelVisible(3, RadarLabelMode::Day));
  CHECK(!radarRingLabelVisible(2, RadarLabelMode::Night));
  CHECK(radarRingLabelVisible(3, RadarLabelMode::Night));
  CHECK(radarRingLabelVisible(2, RadarLabelMode::LocationEstimated));
  CHECK(!radarRingLabelVisible(3, RadarLabelMode::LocationEstimated));

  // "20" box: about 27 x 20 px centered on x = 240, top at y = 154.
  const RadarRect labels[] = {{227, 154, 253, 173}};
  CHECK(radarCallsignBlocked({200, 160, 260, 178}, labels, 1));   // Over the label
  CHECK(radarCallsignBlocked({253, 173, 300, 190}, labels, 1));   // Touches a corner
  CHECK(!radarCallsignBlocked({254, 160, 320, 178}, labels, 1));  // Just right of it
  CHECK(!radarCallsignBlocked({200, 174, 260, 192}, labels, 1));  // Just below it
  CHECK(!radarCallsignBlocked({200, 160, 260, 178}, labels, 0));  // No labels
}

static void testRadarProjection() {
  puts("radar projection: distance and bearing to a point on the screen");
  // North is up, east is right. At 40 km the outer ring (180 px) is 40 km.
  RadarPoint p = radarProject(40.0f, 0.0f, 40);
  CHECK(p.visible && p.x == 240 && p.y == 60);
  p = radarProject(20.0f, 90.0f, 40);
  CHECK(p.visible && p.x == 330 && p.y == 240);
  p = radarProject(10.0f, 180.0f, 40);
  CHECK(p.visible && p.x == 240 && p.y == 285);
  p = radarProject(30.0f, 270.0f, 40);
  CHECK(p.visible && p.x == 105 && p.y == 240);
  p = radarProject(40.0f, 45.0f, 40);  // 180 px at 45 degrees: 127.3 px each way
  CHECK(p.visible && p.x == 367 && p.y == 113);
  p = radarProject(0.0f, 123.0f, 40);  // Right above home
  CHECK(p.visible && p.x == 240 && p.y == 240);

  // The scale follows the range: 40 km is the outer ring at 40 km, the
  // second ring at 80 km, and outside the radar at 20 km.
  p = radarProject(40.0f, 0.0f, 80);
  CHECK(p.visible && p.x == 240 && p.y == 150);
  p = radarProject(10.0f, 0.0f, 20);
  CHECK(p.visible && p.x == 240 && p.y == 150);
  CHECK(!radarProject(40.0f, 0.0f, 20).visible);

  // Outside the range or invalid: not drawn.
  CHECK(!radarProject(40.1f, 0.0f, 40).visible);
  CHECK(!radarProject(-1.0f, 0.0f, 40).visible);
  CHECK(!radarProject(NAN, 0.0f, 40).visible);
  CHECK(!radarProject(5.0f, 0.0f, 0).visible);

  // From an aircraft, after aircraftDerive(). Home is Zaandam (52.4386, 4.8133).
  Aircraft a = {};
  a.hasPosition = true;
  a.lat = 52.6186f;  // 0.18 degree north: about 20 km
  a.lon = 4.8133f;
  aircraftDerive(a, 52.4386f, 4.8133f);
  p = radarProject(a, 40);
  CHECK(p.visible && p.x == 240 && p.y >= 148 && p.y <= 152);
  CHECK(!radarProject(a, 10).visible);  // 20 km is outside a 10 km range
  a.hasPosition = false;
  CHECK(!radarProject(a, 40).visible);
}

static void testAltitudeBand() {
  puts("altitude bands of the aircraft colors");
  CHECK(altitudeBandMeters(0) == 0);
  CHECK(altitudeBandMeters(999) == 0);
  CHECK(altitudeBandMeters(1000) == 1);
  CHECK(altitudeBandMeters(2999) == 1);
  CHECK(altitudeBandMeters(3000) == 2);
  CHECK(altitudeBandMeters(6000) == 3);
  CHECK(altitudeBandMeters(8999) == 3);
  CHECK(altitudeBandMeters(9000) == 4);
  CHECK(altitudeBandMeters(-200) == 0);  // Below sea level near Schiphol
  Aircraft a = {};
  a.altitudeFt = 3280;  // 999.7 m: rounds to 1000 m
  CHECK(aircraftAltitudeMeters(a) == 1000);
  CHECK(aircraftAltitudeBand(a) == 1);
  a.altitudeFt = 2500;  // 762 m
  CHECK(aircraftAltitudeBand(a) == 0);
  a.altitudeFt = 14000;  // 4267 m
  CHECK(aircraftAltitudeBand(a) == 2);
  a.altitudeFt = 25000;  // 7620 m
  CHECK(aircraftAltitudeBand(a) == 3);
  a.altitudeFt = 36000;  // 10973 m
  CHECK(aircraftAltitudeBand(a) == 4);
  a.onGround = true;  // On the ground counts as low, whatever the altitude says
  CHECK(aircraftAltitudeMeters(a) == 0);
  CHECK(aircraftAltitudeBand(a) == 0);
}

static Aircraft radarTestAircraft(const char* callsign, float distanceKm, int bearingDeg) {
  Aircraft a = {};
  snprintf(a.callsign, sizeof(a.callsign), "%s", callsign);
  a.hasPosition = true;
  a.distanceKm = distanceKm;
  a.bearingDeg = static_cast<int16_t>(bearingDeg);
  return a;
}

static void testRadarPlaceAircraft() {
  puts("radar: icons, callsign sides, label limit and overlap");
  // Callsign side: right of the icon, or left from x = 320.
  RadarRect r = radarCallsignRect(200, 100, 60, 22);
  CHECK(r.x1 == 216 && r.x2 == 275 && r.y1 == 89 && r.y2 == 110);
  r = radarCallsignRect(320, 100, 60, 22);
  CHECK(r.x2 == 304 && r.x1 == 245);
  r = radarCallsignRect(319, 100, 60, 22);
  CHECK(r.x1 == 335);
  r = radarCallsignRectSide(200, 100, 60, 22, true);
  CHECK(r.x2 == 184 && r.x1 == 125);
  CHECK(radarRectOnScreen({200, 200, 280, 280}));
  CHECK(!radarRectOnScreen({380, 60, 400, 80}));  // Corner past the 230 px circle

  // Six aircraft, nearest first. One without position, one out of range,
  // one without a callsign.
  Aircraft list[7] = {
      radarTestAircraft("AAA1", 10.0f, 180),  // (240, 285), label right
      radarTestAircraft("BBB2", 20.0f, 90),   // (330, 240), label left
      radarTestAircraft("", 22.0f, 135),      // No callsign: never labeled
      radarTestAircraft("CCC3", 25.0f, 270),  // (127, 240)
      radarTestAircraft("DDD4", 30.0f, 225),
      radarTestAircraft("EEE5", 35.0f, 315),  // 5th labeled candidate: over the limit
      radarTestAircraft("FFF6", 50.0f, 0),    // Outside 40 km
  };
  int widths[7] = {50, 50, 0, 50, 50, 50, 50};
  RadarBlip blips[8];
  int n = radarPlaceAircraft(list, 7, 40, kRadarMaxLabels, false, widths, 22, nullptr, 0,
                             nullptr, blips, 8);
  CHECK(n == 6);  // FFF6 is out of range
  CHECK(blips[0].index == 0 && blips[0].x == 240 && blips[0].y == 285);
  CHECK(blips[0].labeled && blips[0].iconSize == kRadarIconSizeLabeled);
  CHECK(blips[0].label.x1 == 256 && !blips[0].labelLeft);  // Right of the icon
  CHECK(blips[1].labeled && blips[1].labelLeft && blips[1].label.x2 == 330 - 16);
  CHECK(!blips[2].labeled && blips[2].iconSize == kRadarIconSize);
  CHECK(blips[3].labeled && blips[4].labeled);
  CHECK(!blips[5].labeled && blips[5].iconSize == kRadarIconSize);  // Only 4 labels
  int labels = 0;
  for (int i = 0; i < n; i++) labels += blips[i].labeled ? 1 : 0;
  CHECK(labels == 4);

  // Night: 3 labels and small icons.
  n = radarPlaceAircraft(list, 7, 40, kRadarMaxLabelsNight, true, widths, 22, nullptr, 0,
                         nullptr, blips, 8);
  labels = 0;
  for (int i = 0; i < n; i++) {
    labels += blips[i].labeled ? 1 : 0;
    CHECK(blips[i].iconSize == kRadarIconSize);
  }
  CHECK(labels == 3);

  // The scale follows the range: at 80 km FFF6 (50 km) is visible too.
  n = radarPlaceAircraft(list, 7, 80, kRadarMaxLabels, false, widths, 22, nullptr, 0,
                         nullptr, blips, 8);
  CHECK(n == 7);

  // Taken on its own side: the callsign moves to the other side.
  const RadarRect rightOfAaa = {250, 280, 300, 300};
  n = radarPlaceAircraft(list, 7, 40, kRadarMaxLabels, false, widths, 22, &rightOfAaa, 1,
                         nullptr, blips, 8);
  CHECK(blips[0].labeled && blips[0].labelLeft && blips[0].label.x2 == 240 - 16);

  // Taken on both sides: the place goes to the next aircraft. With 1 label
  // the second aircraft gets it; with 4 the four after the blocked one.
  const RadarRect bothSides = {150, 270, 330, 300};
  n = radarPlaceAircraft(list, 7, 40, 1, false, widths, 22, &bothSides, 1, nullptr, blips, 8);
  CHECK(!blips[0].labeled && blips[0].iconSize == kRadarIconSize);
  CHECK(blips[1].labeled);
  n = radarPlaceAircraft(list, 7, 40, kRadarMaxLabels, false, widths, 22, &bothSides, 1,
                         nullptr, blips, 8);
  labels = 0;
  for (int i = 0; i < n; i++) labels += blips[i].labeled ? 1 : 0;
  CHECK(labels == 4);
  CHECK(!blips[0].labeled && blips[5].labeled);  // EEE5 now gets a callsign

  // Two aircraft close together: the nearer one keeps its own side. The
  // callsign of the second would cover the first icon on the right, so it
  // goes to the left.
  Aircraft close[2] = {
      radarTestAircraft("NEAR", 10.0f, 270),  // (195, 240), label 211..270
      radarTestAircraft("FAR", 12.5f, 270),   // (184, 240): right label 200.. over NEAR
  };
  int closeWidths[2] = {60, 60};
  n = radarPlaceAircraft(close, 2, 40, kRadarMaxLabels, false, closeWidths, 22, nullptr, 0,
                         nullptr, blips, 2);
  CHECK(n == 2);
  CHECK(blips[0].labeled && !blips[0].labelLeft);
  CHECK(blips[1].labeled && blips[1].labelLeft && blips[1].label.x2 == 184 - 16);

  // The home point as an obstacle: just west of home the callsign would
  // cover it on the right, so it goes to the left.
  Aircraft west[1] = {radarTestAircraft("WEST", 4.0f, 270)};  // (222, 240)
  int westWidth[1] = {50};
  const RadarRect home = radarIconRect(240, 240, 20);
  n = radarPlaceAircraft(west, 1, 40, kRadarMaxLabels, false, westWidth, 22, &home, 1, nullptr,
                         blips, 1);
  CHECK(n == 1 && blips[0].labeled && blips[0].labelLeft);

  // Near the round edge: on the right the callsign would leave the screen.
  Aircraft edge[1] = {radarTestAircraft("EDGE", 40.0f, 25)};  // (316, 77)
  int edgeWidth[1] = {60};
  n = radarPlaceAircraft(edge, 1, 40, kRadarMaxLabels, false, edgeWidth, 22, nullptr, 0,
                         nullptr, blips, 1);
  CHECK(n == 1 && blips[0].labeled && blips[0].labelLeft);

  // Sticky callsigns: an aircraft that had its callsign on the left keeps it
  // there, even though right is its own side and free.
  signed char hints[7] = {kRadarHintLeft, kRadarNoHint, kRadarNoHint, kRadarNoHint,
                          kRadarNoHint,   kRadarNoHint, kRadarNoHint};
  n = radarPlaceAircraft(list, 7, 40, kRadarMaxLabels, false, widths, 22, nullptr, 0, hints,
                         blips, 8);
  CHECK(blips[0].labeled && blips[0].labelLeft);
  // And a farther aircraft that had the only callsign keeps it, instead of
  // it jumping to a nearer one.
  signed char hintsFar[7] = {kRadarNoHint, kRadarNoHint, kRadarNoHint, kRadarNoHint,
                             kRadarHintRight, kRadarNoHint, kRadarNoHint};
  n = radarPlaceAircraft(list, 7, 40, 1, false, widths, 22, nullptr, 0, hintsFar, blips, 8);
  CHECK(!blips[0].labeled && blips[4].labeled && !blips[4].labelLeft);
  // A sticky callsign that is taken on both sides gives its place away.
  n = radarPlaceAircraft(list, 7, 40, 1, false, widths, 22, &bothSides, 1, hints, blips, 8);
  CHECK(!blips[0].labeled && blips[1].labeled);

  // Aircraft on the ground are not shown and do not take a callsign.
  Aircraft withGround[3] = {
      radarTestAircraft("GND1", 5.0f, 180),
      radarTestAircraft("FLY1", 10.0f, 90),
      radarTestAircraft("FLY2", 20.0f, 0),
  };
  withGround[0].onGround = true;
  int groundWidths[3] = {40, 40, 40};
  n = radarPlaceAircraft(withGround, 3, 40, 1, false, groundWidths, 22, nullptr, 0, nullptr,
                         blips, 8);
  CHECK(n == 2);
  CHECK(blips[0].index == 1 && blips[0].labeled);  // The label goes to FLY1
  CHECK(!radarShowsAircraft(withGround[0], 40));
  CHECK(radarShowsAircraft(withGround[1], 40));
  CHECK(!radarShowsAircraft(withGround[2], 10));  // Outside the range

  // maxOut limits the output.
  CHECK(radarPlaceAircraft(list, 7, 40, kRadarMaxLabels, false, widths, 22, nullptr, 0,
                           nullptr, blips, 2) == 2);
}

static void testRadarSweep() {
  puts("radar sweep turns at the right speed and redraws only its slice");
  // 6 s per revolution in the day, 14 s at night; trail only in the day.
  CHECK(sweepPeriodMs(false) == 6000 && sweepPeriodMs(true) == 14000);
  CHECK(sweepTrailDeg(false) == 30 && sweepTrailDeg(true) == 0);
  CHECK(sweepAngleDeg(0, 6000) == 0);
  CHECK(sweepAngleDeg(1500, 6000) == 90);   // A quarter turn: east
  CHECK(sweepAngleDeg(3000, 6000) == 180);
  CHECK(sweepAngleDeg(5999, 6000) == 359);
  CHECK(sweepAngleDeg(6000, 6000) == 0);    // Next revolution
  CHECK(sweepAngleDeg(7000, 14000) == 180);
  CHECK(sweepAngleDeg(100, 0) == 0);        // No period: stands still
  // The clock wrapping around does not break it.
  CHECK(sweepAngleDeg(0xFFFFFFFFu, 6000) >= 0 && sweepAngleDeg(0xFFFFFFFFu, 6000) < 360);

  CHECK(sweepWrapDeg(-30) == 330 && sweepWrapDeg(390) == 30 && sweepWrapDeg(-720) == 0);
  // LVGL counts from east: north is 270, east 0.
  CHECK(sweepLvglAngle(0) == 270 && sweepLvglAngle(90) == 0 && sweepLvglAngle(180) == 90);
  CHECK(sweepOpa(7) == 18 && sweepOpa(12) == 31 && sweepOpa(100) == 255 && sweepOpa(0) == 0);

  const SweepPoint n = sweepPoint(240, 240, 180, 0);
  const SweepPoint e = sweepPoint(240, 240, 180, 90);
  CHECK(n.x == 240 && n.y == 60);
  CHECK(e.x == 420 && e.y == 240);

  // A line pointing north: from the center straight up.
  RadarRect r = sweepSliceBounds(240, 240, 180, 0, 0, 0);
  CHECK(r.x1 == 240 && r.x2 == 240 && r.y1 == 60 && r.y2 == 240);
  // The north-east quarter, padded by 3.
  r = sweepSliceBounds(240, 240, 180, 0, 90, 3);
  CHECK(r.x1 == 237 && r.y1 == 57 && r.x2 == 423 && r.y2 == 243);
  // A slice across north reaches the top of the circle.
  r = sweepSliceBounds(240, 240, 180, 350, 20, 0);
  CHECK(r.y1 == 60 && r.x1 < 240 && r.x2 > 240 && r.y2 == 240);
  // A slice across west reaches the left edge, but not the top.
  r = sweepSliceBounds(240, 240, 180, 260, 20, 0);
  CHECK(r.x1 == 60 && r.y1 > 60 && r.x2 == 240);
  // A full turn is the whole disc.
  r = sweepSliceBounds(240, 240, 180, 123, 360, 2);
  CHECK(r.x1 == 58 && r.y1 == 58 && r.x2 == 422 && r.y2 == 422);

  // Moving from 40 to 43 degrees in the day redraws 10 to 43 degrees: the old
  // fan (10 to 40) and the new one (13 to 43). Both lie in the north-east.
  r = sweepDirtyArea(240, 240, 180, 40, 43, 30, 0);
  const RadarRect expected = sweepSliceBounds(240, 240, 180, 10, 33, 0);
  CHECK(r.x1 == expected.x1 && r.y1 == expected.y1 && r.x2 == expected.x2 &&
        r.y2 == expected.y2);
  CHECK(r.x1 == 240 && r.y2 == 240 && r.x2 < 420 && r.y1 > 60);
  // Small enough: far less than the whole radar (360 x 360).
  CHECK((r.x2 - r.x1 + 1) * (r.y2 - r.y1 + 1) < 360 * 360 / 4);
  // Crossing north (358 to 2) wraps around.
  r = sweepDirtyArea(240, 240, 180, 358, 2, 30, 0);
  CHECK(r.y1 == 60 && r.x1 < 240 && r.x2 > 240);
  // At night only the line: from 90 to 92 is a thin strip to the east.
  r = sweepDirtyArea(240, 240, 180, 90, 92, 0, 0);
  CHECK(r.x1 == 240 && r.x2 == 420 && r.y1 == 240 && r.y2 - r.y1 < 10);
  // A big jump (screen stalled) redraws the whole disc.
  r = sweepDirtyArea(240, 240, 180, 0, 340, 30, 0);
  CHECK(r.x1 == 60 && r.y1 == 60 && r.x2 == 420 && r.y2 == 420);
}

static void testRadarNoAircraft() {
  puts("radar: no aircraft in range message and the next range");
  // Next range: 20 -> 40 -> 80, nothing after 80.
  CHECK(radarNextRangeKm(20) == 40);
  CHECK(radarNextRangeKm(40) == 80);
  CHECK(radarNextRangeKm(80) == 0);
  CHECK(radarNextRangeKm(100) == 0);
  CHECK(radarNextRangeKm(30) == 40);  // An odd range goes to the next standard one
  CHECK(radarNextRangeKm(0) == 20);

  // Counting uses the same rule as the radar: in range, with a position and
  // flying.
  Aircraft list[4] = {
      radarTestAircraft("AAA1", 30.0f, 90),
      radarTestAircraft("BBB2", 60.0f, 180),  // Only inside 80 km
      radarTestAircraft("CCC3", 10.0f, 0),
      radarTestAircraft("DDD4", 5.0f, 270),
  };
  list[2].onGround = true;     // On the ground: never shown
  list[3].hasPosition = false;  // No position: never shown
  CHECK(radarCountAircraft(list, 4, 20) == 0);
  CHECK(radarCountAircraft(list, 4, 40) == 1);
  CHECK(radarCountAircraft(list, 4, 80) == 2);
  CHECK(radarCountAircraft(list, 0, 40) == 0);
  CHECK(radarCountAircraft(list + 2, 2, 80) == 0);  // Only ground and no position

  // The message: only with data and nothing on the radar.
  CHECK(!radarShowsNoAircraft(false, 0));  // Before the first data: no message
  CHECK(radarShowsNoAircraft(true, 0));
  CHECK(!radarShowsNoAircraft(true, 1));
  CHECK(radarShowsNoAircraft(true, radarCountAircraft(list, 4, 20)));
  CHECK(!radarShowsNoAircraft(true, radarCountAircraft(list, 4, 40)));
  CHECK(radarShowsNoAircraft(true, radarCountAircraft(list + 2, 2, 80)));

  char text[32];
  radarNoAircraftSubtitle(40, text, sizeof(text));
  CHECK(strcmp(text, "Binnen 40 km is het stil") == 0);
  radarNoAircraftSubtitle(80, text, sizeof(text));
  CHECK(strcmp(text, "Binnen 80 km is het stil") == 0);
}

// Checks one busy-sky layout: at most `maxLabels` callsigns, and no callsign
// touches an obstacle, another callsign or any icon, or leaves the screen.
static void checkBusyLayout(const Aircraft* list, const RadarBlip* blips, int n, int maxLabels,
                            const RadarRect* obstacles, int obstacleCount) {
  int labels = 0;
  for (int i = 0; i < n; i++) {
    if (!blips[i].labeled) continue;
    labels++;
    const RadarRect& r = blips[i].label;
    CHECK(list[blips[i].index].callsign[0] != '\0');
    CHECK(radarRectOnScreen(r));
    CHECK(!radarCallsignBlocked(r, obstacles, obstacleCount));
    for (int j = 0; j < n; j++) {
      if (j == i) continue;
      CHECK(!radarRectsOverlap(r, radarIconRect(blips[j].x, blips[j].y, blips[j].iconSize)));
      if (blips[j].labeled) CHECK(!radarRectsOverlap(r, blips[j].label));
    }
  }
  CHECK(labels <= maxLabels);
  CHECK(labels >= 1);  // A busy sky still shows callsigns
}

static void testRadarBusySky() {
  puts("radar: busy sky of 20+ aircraft stays readable");
  static AircraftList list;
  static RadarBlip blips[kMaxAircraft];
  int widths[kMaxAircraft];
  // The ring labels at 40 km by day and the home point, as on the screen.
  const RadarRect obstacles[] = {
      {222, 154, 258, 172}, {222, 109, 258, 127}, {212, 64, 268, 82}, {226, 226, 254, 254}};
  signed char hints[kMaxAircraft];
  for (int step = 0; step < 120; step += 7) {  // Two minutes, as the aircraft fly
    fakeBusySky(52.4386f, 4.8133f, static_cast<float>(step), list);
    const int count = static_cast<int>(list.count);
    CHECK(count == kBusySkyCount);
    for (int i = 0; i < count; i++) {
      widths[i] = 9 * static_cast<int>(strlen(list.items[i].callsign));
      if (i > 0) CHECK(list.items[i - 1].distanceKm <= list.items[i].distanceKm);
    }
    CHECK(radarCountAircraft(list.items, count, 40) >= 20);
    int n = radarPlaceAircraft(list.items, count, 40, kRadarMaxLabels, false, widths, 22,
                               obstacles, 4, nullptr, blips, kMaxAircraft);
    CHECK(n >= 20);
    checkBusyLayout(list.items, blips, n, kRadarMaxLabels, obstacles, 4);
    // Hints from this layout, as the screen passes them on the next update.
    for (int i = 0; i < count; i++) hints[i] = kRadarNoHint;
    for (int i = 0; i < n; i++) {
      if (blips[i].labeled) hints[blips[i].index] = blips[i].labelLeft ? kRadarHintLeft : kRadarHintRight;
    }
    n = radarPlaceAircraft(list.items, count, 40, kRadarMaxLabels, false, widths, 22, obstacles,
                           4, hints, blips, kMaxAircraft);
    checkBusyLayout(list.items, blips, n, kRadarMaxLabels, obstacles, 4);
    // Night: 3 callsigns.
    n = radarPlaceAircraft(list.items, count, 40, kRadarMaxLabelsNight, true, widths, 22,
                           obstacles, 4, nullptr, blips, kMaxAircraft);
    checkBusyLayout(list.items, blips, n, kRadarMaxLabelsNight, obstacles, 4);
  }
  // The same time gives the same sky; later the aircraft have moved.
  static AircraftList again;
  fakeBusySky(52.4386f, 4.8133f, 30.0f, list);
  fakeBusySky(52.4386f, 4.8133f, 30.0f, again);
  CHECK(strcmp(list.items[0].icao, again.items[0].icao) == 0);
  CHECK(list.items[0].lat == again.items[0].lat);
  fakeBusySky(52.4386f, 4.8133f, 90.0f, again);
  bool moved = false;
  for (size_t i = 0; i < list.count; i++) {
    for (size_t j = 0; j < again.count; j++) {
      if (strcmp(list.items[i].icao, again.items[j].icao) == 0 &&
          list.items[i].lat != again.items[j].lat) {
        moved = true;
      }
    }
  }
  CHECK(moved);
  // Every aircraft stays inside the range, also after a long time.
  fakeBusySky(52.4386f, 4.8133f, 3600.0f, list);
  for (size_t i = 0; i < list.count; i++) CHECK(list.items[i].distanceKm <= 40.0f);
}

static void testRadarLabelSlots() {
  puts("radar: callsigns keep their label object");
  const char* slots[kRadarMaxLabels] = {"AAA111", "BBB222", "", "CCC333"};
  int slotOf[kRadarMaxLabels + 1];  // One more than there are labels, see the last case
  // BBB222 and CCC333 stay, DDD444 takes a free label (the first one free).
  const char* wanted[] = {"CCC333", "DDD444", "BBB222"};
  radarAssignLabelSlots(slots, kRadarMaxLabels, wanted, 3, slotOf);
  CHECK(slotOf[0] == 3 && slotOf[2] == 1);
  CHECK(slotOf[1] == 0);
  // Nothing changes: every callsign keeps its label.
  const char* same[] = {"AAA111", "BBB222", "CCC333"};
  radarAssignLabelSlots(slots, kRadarMaxLabels, same, 3, slotOf);
  CHECK(slotOf[0] == 0 && slotOf[1] == 1 && slotOf[2] == 3);
  // An aircraft without an ICAO address still gets a free label.
  const char* noIcao[] = {"", "AAA111"};
  radarAssignLabelSlots(slots, kRadarMaxLabels, noIcao, 2, slotOf);
  CHECK(slotOf[1] == 0 && slotOf[0] == 1);
  // More wanted than labels: the rest gets -1.
  const char* many[] = {"E1", "E2", "E3", "E4", "E5"};
  radarAssignLabelSlots(slots, 4, many, 5, slotOf);
  CHECK(slotOf[0] == 0 && slotOf[3] == 3 && slotOf[4] == -1);
}

static void testRadarEdgeInfo() {
  puts("radar: edge info, aircraft count and time");
  char text[8];
  radarFormatCount(false, 0, text, sizeof(text));
  CHECK(strcmp(text, "") == 0);  // Not known: only the icon
  radarFormatCount(false, 5, text, sizeof(text));
  CHECK(strcmp(text, "") == 0);
  radarFormatCount(true, -1, text, sizeof(text));
  CHECK(strcmp(text, "") == 0);
  radarFormatCount(true, 0, text, sizeof(text));
  CHECK(strcmp(text, "0") == 0);
  radarFormatCount(true, 3, text, sizeof(text));
  CHECK(strcmp(text, "3") == 0);
  radarFormatCount(true, 99, text, sizeof(text));
  CHECK(strcmp(text, "99") == 0);
  radarFormatCount(true, 100, text, sizeof(text));
  CHECK(strcmp(text, "99+") == 0);
  radarFormatCount(true, 12, text, 2);  // Too small a buffer: cut off, still a string
  CHECK(strcmp(text, "1") == 0);

  // Icon, gap and text centered as one row in the 60 px box.
  RadarCornerLayout l = radarCornerLayout(60, 16, 8, 12);
  CHECK(l.iconX == 12 && l.textX == 36);
  CHECK(l.iconX == 60 - (l.textX + 12));  // Same space left and right
  l = radarCornerLayout(60, 16, 8, 24);
  CHECK(l.iconX == 6 && l.textX == 30);
  // Night: only the moon, centered.
  l = radarCornerLayout(60, 16, 8, 0);
  CHECK(l.iconX == 22 && l.textX == 22);
  // Vertical: the icon and the text line sit on the middle of the 24 px box.
  CHECK(radarCornerTop(83, 24, 16) == 87);
  CHECK(radarCornerTop(83, 24, 24) == 83);
  CHECK(radarCornerTop(83, 24, 26) == 82);

  // The time uses the same text as the clock: "14:32", "--:--" while unknown.
  ClockData clock;
  clocklogic::formatTime(clock, text, sizeof(text));
  CHECK(strcmp(text, "--:--") == 0);
  clock.timeValid = true;
  clock.hour = 14;
  clock.minute = 32;
  clocklogic::formatTime(clock, text, sizeof(text));
  CHECK(strcmp(text, "14:32") == 0);
}

static void testRadarNoticeChoice() {
  puts("radar notices: at most one, in order 7g, 7f, card, 7d");
  RadarNoticeWants w = {false, false, false, false};
  CHECK(radarChooseNotice(w) == RadarNotice::None);
  w.noAircraft = true;
  CHECK(radarChooseNotice(w) == RadarNotice::NoAircraft);
  w.locationCard = true;  // "Postcode niet gevonden" goes before 7d
  CHECK(radarChooseNotice(w) == RadarNotice::LocationCard);
  w.searching = true;
  CHECK(radarChooseNotice(w) == RadarNotice::Searching);
  w.noData = true;  // 7g goes before everything, also during a retry
  CHECK(radarChooseNotice(w) == RadarNotice::NoData);
  w = {true, false, false, false};
  CHECK(radarChooseNotice(w) == RadarNotice::NoData);

  // 7g only once no aircraft are left on the radar.
  CHECK(radarShowsNoData(true, 0));
  CHECK(!radarShowsNoData(true, 3));
  CHECK(!radarShowsNoData(false, 0));

  // The count is unknown before data, while 7f holds the aircraft and in 7g.
  CHECK(!radarCountKnown(false, 0, false, false));
  CHECK(radarCountKnown(true, 0, false, false));  // A real 0
  CHECK(radarCountKnown(true, 5, false, false));
  CHECK(radarCountKnown(false, 5, false, false));  // Failing, aircraft still shown
  CHECK(!radarCountKnown(true, 5, true, false));   // 7f still has to stay
  CHECK(!radarCountKnown(false, 0, false, true));  // 7g
}

static void testRadarSearchTiming() {
  puts("radar notices: 7f waits 0.8 s, stays 1 s, slow after 4 s");
  // Data within 0.8 s: 7f never appears.
  RadarSearch s;
  s.update(false, 0, 1000);
  CHECK(!s.shown());
  s.update(false, 0, 1799);
  CHECK(!s.shown() && !s.holding());
  s.update(true, 4, 1799);
  CHECK(!s.shown() && !s.holding());

  // No data for 0.8 s: 7f appears and stays at least 1 s, also with data.
  s = RadarSearch();
  s.update(false, 0, 1000);
  s.update(false, 0, 1800);
  CHECK(s.shown() && !s.holding());
  s.update(true, 4, 2000);  // Data after 0.2 s of 7f: the aircraft wait
  CHECK(s.shown() && s.holding());
  s.update(true, 4, 2799);
  CHECK(s.shown() && s.holding());
  s.update(true, 4, 2800);
  CHECK(!s.shown() && !s.holding());

  // Data, but nothing in range: same timing, then 7d (not waiting any more).
  s = RadarSearch();
  s.update(false, 0, 0);
  s.update(false, 0, 900);
  CHECK(s.shown());
  s.update(true, 0, 1000);
  CHECK(s.shown() && s.holding());
  s.update(true, 0, 1900);
  CHECK(!s.shown());

  // A new place or range: the data is thrown away, 7f starts over.
  s.update(false, 0, 5000);
  CHECK(!s.shown());
  s.update(false, 0, 5800);
  CHECK(s.shown());

  // Aircraft still on the radar while there is no data (fetch failing):
  // no 7f over the aircraft.
  s = RadarSearch();
  s.update(false, 3, 0);
  s.update(false, 3, 10000);
  CHECK(!s.shown());

  // The second line: postcode, range, and after 4 s of waiting "slow".
  s = RadarSearch();
  s.update(false, 0, 100);
  CHECK(s.line(true, 100) == RadarSearchLine::Postcode);
  CHECK(s.line(false, 100) == RadarSearchLine::Range);
  CHECK(s.line(false, 4099) == RadarSearchLine::Range);
  CHECK(s.line(false, 4100) == RadarSearchLine::Slow);
  CHECK(s.line(true, 20000) == RadarSearchLine::Postcode);

  // Wraps around with the millisecond counter.
  s = RadarSearch();
  s.update(false, 0, 0xFFFFFF00u);
  s.update(false, 0, 0x00000300u);  // 0x400 ms later
  CHECK(s.shown());

  char text[48];
  radarSearchLineText(RadarSearchLine::Postcode, 40, text, sizeof(text));
  CHECK(strcmp(text, "Postcode opzoeken") == 0);
  radarSearchLineText(RadarSearchLine::Range, 40, text, sizeof(text));
  CHECK(strcmp(text, "Binnen 40 km") == 0);
  radarSearchLineText(RadarSearchLine::Range, 80, text, sizeof(text));
  CHECK(strcmp(text, "Binnen 80 km") == 0);
  radarSearchLineText(RadarSearchLine::Slow, 40, text, sizeof(text));
  CHECK(strcmp(text, "Dit duurt langer dan normaal") == 0);
}

static void testRadarSearchAnimation() {
  puts("radar notices: the aircraft of 7f moves in 20 steps, then 2 away");
  CHECK(radarSearchStep(0, false) == 0);
  CHECK(radarSearchStep(124, false) == 0);
  CHECK(radarSearchStep(125, false) == 1);
  CHECK(radarSearchStep(2749, false) == 21);
  CHECK(radarSearchStep(2750, false) == 0);  // A round takes 2.75 s
  CHECK(radarSearchStep(250, true) == 1);    // Night: half as fast
  CHECK(radarSearchStep(5500, true) == 0);   // 5.5 s a round
  CHECK(radarSearchPlaneVisible(0) && radarSearchPlaneVisible(19));
  CHECK(!radarSearchPlaneVisible(20) && !radarSearchPlaneVisible(21));
  CHECK(radarSearchPlaneX(0) == -78);
  CHECK(radarSearchPlaneX(19) == 74);
  CHECK(radarSearchPlaneX(10) - radarSearchPlaneX(9) == 8);
  // Tail: pieces of 8 px, the first starting 12 px left of the middle.
  CHECK(radarSearchTailLeft(0, 0) == -20);
  CHECK(radarSearchTailLeft(0, 3) == -44);
  // At the left end the pieces outside the line are left out.
  CHECK(!radarSearchTailVisible(radarSearchPlaneX(0), 0));
  CHECK(radarSearchTailVisible(radarSearchPlaneX(3), 0));   // -54 - 20 = -74
  CHECK(!radarSearchTailVisible(radarSearchPlaneX(3), 1));  // -82
  CHECK(radarSearchTailVisible(radarSearchPlaneX(19), 3));
}

void runRadarTests() {
  testRadarRings();
  testRadarRingLabelLayout();
  testRadarProjection();
  testAltitudeBand();
  testRadarPlaceAircraft();
  testRadarBusySky();
  testRadarLabelSlots();
  testRadarSweep();
  testRadarNoAircraft();
  testRadarEdgeInfo();
  testRadarNoticeChoice();
  testRadarSearchTiming();
  testRadarSearchAnimation();
}
