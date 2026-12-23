// Radar screen: rings, projection, altitude colors and aircraft placement.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/ui/altitude_band.h"
#include "../src/ui/radar_logic.h"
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

void runRadarTests() {
  testRadarRings();
  testRadarRingLabelLayout();
  testRadarProjection();
  testAltitudeBand();
  testRadarPlaceAircraft();
}
