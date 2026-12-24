// Aircraft list ("In de buurt"): which aircraft are listed, row texts and the
// arc-shaped scroll bar.
#include <stdio.h>
#include <string.h>

#include "../src/ui/list_logic.h"
#include "test_check.h"

static Aircraft listTestAircraft(const char* callsign, float distanceKm, int altitudeFt) {
  Aircraft a = {};
  snprintf(a.callsign, sizeof(a.callsign), "%s", callsign);
  a.hasPosition = true;
  a.distanceKm = distanceKm;
  a.altitudeFt = altitudeFt;
  return a;
}

static void testListLayout() {
  puts("list: 5 rows of 60 x 320 px from y = 114, centered");
  CHECK(kListVisibleRows == 5);
  CHECK(kListRowHeight == 60);
  CHECK(kListRowWidth == 320);
  CHECK(kListTop == 114);
  CHECK(kListX * 2 + kListRowWidth == 480);
  CHECK(kListViewHeight == 300);
}

static void testListCollect() {
  puts("list: same aircraft as the radar, nearest first, total counted past the cap");
  Aircraft list[5] = {
      listTestAircraft("A", 2.0f, 3000),
      listTestAircraft("GROUND", 3.0f, 0),
      listTestAircraft("B", 10.0f, 30000),
      listTestAircraft("FAR", 45.0f, 30000),  // Outside the 40 km range
      listTestAircraft("NOPOS", 0.0f, 5000),
  };
  list[1].onGround = true;
  list[4].hasPosition = false;
  int idx[4] = {-1, -1, -1, -1};
  CHECK(listCollect(list, 5, 40, idx, 4) == 2);
  CHECK(idx[0] == 0 && idx[1] == 2 && idx[2] == -1);
  // At 80 km the far one is in range too.
  CHECK(listCollect(list, 5, 80, idx, 4) == 3);
  CHECK(idx[2] == 3);
  // The total keeps counting when only one row fits.
  int one[1] = {-1};
  CHECK(listCollect(list, 5, 80, one, 1) == 3);
  CHECK(one[0] == 0);
  CHECK(listCollect(list, 0, 40, idx, 4) == 0);
}

static void testListFormat() {
  puts("list: altitude and distance texts");
  char t[16];
  listFormatAltitude(1600, t, sizeof(t));
  CHECK(strcmp(t, "1.600 m") == 0);
  listFormatAltitude(1149, t, sizeof(t));
  CHECK(strcmp(t, "1.100 m") == 0);
  listFormatAltitude(1150, t, sizeof(t));
  CHECK(strcmp(t, "1.200 m") == 0);
  listFormatAltitude(800, t, sizeof(t));
  CHECK(strcmp(t, "800 m") == 0);
  listFormatAltitude(960, t, sizeof(t));
  CHECK(strcmp(t, "1.000 m") == 0);
  listFormatAltitude(11582, t, sizeof(t));
  CHECK(strcmp(t, "11.600 m") == 0);
  listFormatAltitude(20, t, sizeof(t));
  CHECK(strcmp(t, "0 m") == 0);
  listFormatAltitude(-198, t, sizeof(t));
  CHECK(strcmp(t, "0 m") == 0);

  listFormatDistance(17.2f, t, sizeof(t));
  CHECK(strcmp(t, "17 km") == 0);
  listFormatDistance(10.5f, t, sizeof(t));
  CHECK(strcmp(t, "11 km") == 0);
  listFormatDistance(10.0f, t, sizeof(t));
  CHECK(strcmp(t, "10 km") == 0);
  listFormatDistance(9.96f, t, sizeof(t));
  CHECK(strcmp(t, "10 km") == 0);
  listFormatDistance(9.94f, t, sizeof(t));
  CHECK(strcmp(t, "9,9 km") == 0);
  listFormatDistance(4.5f, t, sizeof(t));
  CHECK(strcmp(t, "4,5 km") == 0);
  listFormatDistance(0.0f, t, sizeof(t));
  CHECK(strcmp(t, "0,0 km") == 0);
  listFormatDistance(-1.0f, t, sizeof(t));
  CHECK(strcmp(t, "0,0 km") == 0);
}

static void testListRow() {
  puts("list: row texts, color band and heading");
  Aircraft a = listTestAircraft("KLM1683", 14.2f, 2625);  // 800 m
  snprintf(a.type, sizeof(a.type), "B738");
  a.trackDeg = 275;
  ListRow row;
  listRowFor(a, row);
  CHECK(strcmp(row.callsign, "KLM1683") == 0);
  CHECK(strcmp(row.detail, "B738 \xC2\xB7 800 m") == 0);
  CHECK(strcmp(row.distance, "14 km") == 0);
  CHECK(row.band == 0);  // Below 1 km: orange
  CHECK(row.headingDeg == 275);

  // Without type only the altitude; without callsign the registration.
  Aircraft b = listTestAircraft("", 3.0f, 17060);  // 5.200 m
  snprintf(b.registration, sizeof(b.registration), "PH-BXA");
  snprintf(b.icao, sizeof(b.icao), "484A12");
  b.trackDeg = 360;
  listRowFor(b, row);
  CHECK(strcmp(row.callsign, "PH-BXA") == 0);
  CHECK(strcmp(row.detail, "5.200 m") == 0);
  CHECK(strcmp(row.distance, "3,0 km") == 0);
  CHECK(row.band == 2);
  CHECK(row.headingDeg == 0);

  // Without callsign and registration: the ICAO address.
  b.registration[0] = '\0';
  listRowFor(b, row);
  CHECK(strcmp(row.callsign, "484A12") == 0);
}

static void testListArc() {
  puts("list: arc scroll bar length and position");
  CHECK(listMaxScroll(0) == 0);
  CHECK(listMaxScroll(5) == 0);
  CHECK(listMaxScroll(6) == 60);
  CHECK(listMaxScroll(20) == 900);

  // Everything fits: no scroll bar.
  CHECK(!listArcThumb(5, 0).visible);
  CHECK(!listArcThumb(0, 0).visible);

  // 20 rows, 5 visible: a quarter of the 80 degree track.
  ListArcThumb t = listArcThumb(20, 0);
  CHECK(t.visible);
  CHECK(t.startDeg == 320 && t.endDeg == 340);
  t = listArcThumb(20, 900);  // Scrolled to the end
  CHECK(t.startDeg == 380 && t.endDeg == 400);
  t = listArcThumb(20, 450);  // Halfway
  CHECK(t.startDeg == 350 && t.endDeg == 370);
  // Overscroll is clamped.
  t = listArcThumb(20, -40);
  CHECK(t.startDeg == 320);
  t = listArcThumb(20, 2000);
  CHECK(t.endDeg == 400);

  // Very long lists keep a thumb that is still visible.
  t = listArcThumb(kListMaxRows, 0);
  CHECK(t.endDeg - t.startDeg == kListArcMinThumbDeg);
  t = listArcThumb(kListMaxRows, listMaxScroll(kListMaxRows));
  CHECK(t.endDeg == kListArcStartDeg + kListArcSpanDeg);

  // The arc stays inside the round screen with the 10 px margin.
  CHECK(kListArcRadius + kListArcWidth / 2 <= 240 - 10);
}

// "In de buurt 0" only when really nothing flies, not while the data is
// missing or fetching fails (#14).
static void testListUnknown() {
  CHECK(listCountKnown(true, 0, false));    // Data arrived, nothing flies
  CHECK(listCountKnown(true, 12, false));
  CHECK(!listCountKnown(false, 0, false));  // Before the first data
  CHECK(!listCountKnown(false, 0, true));   // "Geen gegevens", list cleared
  CHECK(!listCountKnown(true, 0, true));    // "Geen gegevens" after an empty list
  CHECK(listCountKnown(true, 12, true));    // Fetching fails, aircraft still listed

  CHECK(listEmptyText(false, false) == nullptr);
  CHECK(strcmp(listEmptyText(true, false), "Geen vliegtuigen in de buurt") == 0);
  CHECK(strcmp(listEmptyText(false, true), "Geen gegevens") == 0);
  CHECK(strcmp(listEmptyText(true, true), "Geen gegevens") == 0);
}

void runListTests() {
  testListLayout();
  testListCollect();
  testListFormat();
  testListRow();
  testListArc();
  testListUnknown();
}
