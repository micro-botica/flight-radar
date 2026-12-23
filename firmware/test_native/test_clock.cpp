// Time sync and the clock screen.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/data/time_core.h"
#include "../src/ui/clock_logic.h"
#include "test_check.h"

static void testTimeCore() {
  puts("RTC time conversion");
  using namespace timecore;
  RtcTime t;
  t.year = 2026; t.month = 12; t.day = 7; t.hour = 10; t.minute = 31; t.second = 5;
  int64_t e = toEpoch(t);
  CHECK(e == 1796639465);
  RtcTime back = fromEpoch(e);
  CHECK(back.year == 2026 && back.month == 12 && back.day == 7);
  CHECK(back.hour == 10 && back.minute == 31 && back.second == 5);
  CHECK(weekday(t) == 1);  // Monday
  RtcTime leap = fromEpoch(1709164800);  // 2024-02-29 00:00 UTC
  CHECK(leap.year == 2024 && leap.month == 2 && leap.day == 29);
  uint8_t raw[kRegCount];
  encodeRtc(t, raw);
  CHECK(raw[0] == 0x05 && raw[1] == 0x31 && raw[2] == 0x10);
  CHECK(raw[3] == 0x07 && raw[4] == 1 && raw[5] == 0x12 && raw[6] == 0x26);
  RtcTime dec;
  CHECK(decodeRtc(raw, dec) && toEpoch(dec) == e);
  raw[0] |= kOscillatorStopBit;  // clock lost power
  CHECK(!decodeRtc(raw, dec));
  uint8_t blank[kRegCount] = {0, 0, 0, 1, 6, 1, 0};  // 2000-01-01 after reset
  CHECK(!decodeRtc(blank, dec));
}

// Clock screen texts (no LVGL needed).
static void testClockLogic() {
  char text[48];
  ClockData d;
  clocklogic::formatTime(d, text, sizeof(text));
  CHECK(strcmp(text, "--:--") == 0);
  clocklogic::formatDate(d, text, sizeof(text));
  CHECK(strcmp(text, "Tijd wordt opgehaald") == 0);
  CHECK(clocklogic::secondsArcValue(d) == 0);

  tm t{};
  t.tm_hour = 14; t.tm_min = 32; t.tm_sec = 27;
  t.tm_wday = 1; t.tm_mday = 9; t.tm_mon = 10;  // Monday 9 November
  clocklogic::setTime(d, t);
  clocklogic::formatTime(d, text, sizeof(text));
  CHECK(strcmp(text, "14:32") == 0);
  clocklogic::formatDate(d, text, sizeof(text));
  CHECK(strcmp(text, "maandag 9 november") == 0);
  CHECK(clocklogic::secondsArcValue(d) == 27);

  d.hour = 9; d.minute = 5; d.weekday = 0; d.day = 1; d.month = 1;
  clocklogic::formatTime(d, text, sizeof(text));
  CHECK(strcmp(text, "9:05") == 0);
  clocklogic::formatDate(d, text, sizeof(text));
  CHECK(strcmp(text, "zondag 1 januari") == 0);
  d.weekday = 6; d.day = 31; d.month = 12;
  clocklogic::formatDate(d, text, sizeof(text));
  CHECK(strcmp(text, "zaterdag 31 december") == 0);
  d.month = 13;  // out of range must not crash
  clocklogic::formatDate(d, text, sizeof(text));
  CHECK(strcmp(text, "Tijd wordt opgehaald") == 0);

  clocklogic::formatNearby(d, text, sizeof(text));
  CHECK(strcmp(text, "Naar radar") == 0);
  d.aircraftCount = 0;
  clocklogic::formatNearby(d, text, sizeof(text));
  CHECK(strcmp(text, "0 in de buurt") == 0);
  d.aircraftCount = 3;
  clocklogic::formatNearby(d, text, sizeof(text));
  CHECK(strcmp(text, "3 in de buurt") == 0);
}

static void testClockPin() {
  puts("clock shows the web PIN after a long press");
  ClockData d;
  char text[48];
  CHECK(!clocklogic::pinVisible(d, 1000, 2000));  // no PIN known
  d.webPin = "482913";
  CHECK(!clocklogic::pinVisible(d, 0, 2000));  // no long press
  CHECK(clocklogic::pinVisible(d, 1000, 2000));
  CHECK(clocklogic::pinVisible(d, 1000, 1000 + clocklogic::kPinShowMs - 1));
  CHECK(!clocklogic::pinVisible(d, 1000, 1000 + clocklogic::kPinShowMs));
  CHECK(clocklogic::pinVisible(d, 0xFFFFFF00u, 0x100u));  // millis wrap
  clocklogic::formatPin(d, text, sizeof(text));
  CHECK(strcmp(text, "Pincode 482 913") == 0);
  d.webPin = "012345";
  clocklogic::formatPin(d, text, sizeof(text));
  CHECK(strcmp(text, "Pincode 012 345") == 0);
  d.webPin = "12";
  clocklogic::formatPin(d, text, sizeof(text));
  CHECK(strcmp(text, "Pincode onbekend") == 0);
}

// The seconds arc going back is redrawn in small pieces, not as one square.
static void testSecondsArcPieces() {
  puts("Seconds arc pieces");
  CHECK(clocklogic::secondsArcGoesBack(59, 0));
  CHECK(clocklogic::secondsArcGoesBack(30, 12));
  CHECK(!clocklogic::secondsArcGoesBack(5, 6));
  CHECK(!clocklogic::secondsArcGoesBack(5, 5));

  // New minute: 59 -> 0 gives 12 pieces of 30 degrees, the last one 24.
  int start = -1;
  int end = -1;
  int count = 0;
  int covered = 0;
  while (clocklogic::secondsArcPiece(0, 59, count, start, end)) {
    CHECK(start == count * 30);
    CHECK(end > start && end - start <= 30);
    covered += end - start;
    count++;
  }
  CHECK(count == 12);
  CHECK(start == 330 && end == 354);
  CHECK(covered == 354);

  // Time correction 30 -> 12: 72..180 degrees.
  CHECK(clocklogic::secondsArcPiece(12, 30, 0, start, end) && start == 72 && end == 90);
  CHECK(clocklogic::secondsArcPiece(12, 30, 1, start, end) && start == 90 && end == 120);
  CHECK(clocklogic::secondsArcPiece(12, 30, 3, start, end) && start == 150 && end == 180);
  CHECK(!clocklogic::secondsArcPiece(12, 30, 4, start, end));

  // Nothing to redraw when the arc did not go back.
  CHECK(!clocklogic::secondsArcPiece(0, 0, 0, start, end));
}

void runClockTests() {
  testTimeCore();
  testClockLogic();
  testClockPin();
  testSecondsArcPieces();
}
