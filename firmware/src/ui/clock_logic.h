#pragma once

// Pure logic of the clock screen, free of LVGL so it can be tested on a PC:
// the data the screen shows and the Dutch text for time, date and button.

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

// Everything the clock screen shows. Filled by main.cpp on the board and by
// the simulator with mock data.
struct ClockData {
  bool timeValid = false;  // false until the RTC or NTP gave a time
  int hour = 0;            // 0..23, local time
  int minute = 0;          // 0..59
  int second = 0;          // 0..59
  int weekday = 0;         // 0 = Sunday .. 6 = Saturday
  int day = 1;             // 1..31
  int month = 1;           // 1..12
  const char* profileName = "";  // active location profile, "" hides the row
  int aircraftCount = -1;        // aircraft in range, -1 while unknown
  const char* webPin = "";       // PIN of the web page (#200), "" when unknown
};

namespace clocklogic {

constexpr const char* kWeekdays[7] = {"zondag",  "maandag", "dinsdag", "woensdag",
                                      "donderdag", "vrijdag", "zaterdag"};
constexpr const char* kMonths[12] = {"januari", "februari", "maart",     "april",
                                     "mei",     "juni",     "juli",      "augustus",
                                     "september", "oktober", "november", "december"};

// Copies the local time from a struct tm (as localtime_r gives it).
inline void setTime(ClockData& data, const tm& t) {
  data.timeValid = true;
  data.hour = t.tm_hour;
  data.minute = t.tm_min;
  data.second = t.tm_sec;
  data.weekday = t.tm_wday;
  data.day = t.tm_mday;
  data.month = t.tm_mon + 1;
}

// "14:32", or "--:--" while the time is unknown. Hours without a leading zero.
inline void formatTime(const ClockData& data, char* out, size_t size) {
  if (!data.timeValid) {
    snprintf(out, size, "--:--");
    return;
  }
  snprintf(out, size, "%d:%02d", data.hour, data.minute);
}

// "maandag 9 november", or "Tijd wordt opgehaald" while the time is unknown.
inline void formatDate(const ClockData& data, char* out, size_t size) {
  if (!data.timeValid || data.weekday < 0 || data.weekday > 6 || data.month < 1 ||
      data.month > 12) {
    snprintf(out, size, "Tijd wordt opgehaald");
    return;
  }
  snprintf(out, size, "%s %d %s", kWeekdays[data.weekday], data.day, kMonths[data.month - 1]);
}

// Text of the button that goes to the radar: "3 in de buurt", or "Naar radar"
// while the number of aircraft is not known yet.
inline void formatNearby(const ClockData& data, char* out, size_t size) {
  if (data.aircraftCount < 0) {
    snprintf(out, size, "Naar radar");
    return;
  }
  snprintf(out, size, "%d in de buurt", data.aircraftCount);
}

// How long the PIN of the web page stays on screen after a long press.
constexpr uint32_t kPinShowMs = 30000;

// True while the PIN should replace the date: a long press at shownAtMs
// (0 when there was none) less than kPinShowMs ago, and a PIN to show.
inline bool pinVisible(const ClockData& data, uint32_t shownAtMs, uint32_t nowMs) {
  if (shownAtMs == 0 || data.webPin == nullptr || data.webPin[0] == '\0') return false;
  return nowMs - shownAtMs < kPinShowMs;
}

// "Pincode 482 913": the six digits in two groups, easy to read and type.
inline void formatPin(const ClockData& data, char* out, size_t size) {
  const char* p = data.webPin != nullptr ? data.webPin : "";
  if (strlen(p) != 6) {
    snprintf(out, size, "Pincode onbekend");
    return;
  }
  snprintf(out, size, "Pincode %.3s %.3s", p, p + 3);
}

// Value of the seconds arc, 0..60 (60 is a full circle).
inline int secondsArcValue(const ClockData& data) {
  if (!data.timeValid || data.second < 0) return 0;
  return data.second > 59 ? 59 : data.second;
}

// When the seconds arc goes back (a new minute, or a time correction), LVGL
// would redraw the whole square around the ring in one go. On the board that
// shows as the arc wiping away from top to bottom. The clock screen instead
// redraws only the part of the ring that was lit, in small pieces.
constexpr int kSecondsArcPieceDeg = 30;

inline bool secondsArcGoesBack(int oldValue, int newValue) { return newValue < oldValue; }

// Piece `index` of the ring between newValue and oldValue, in degrees
// clockwise from the top (6 degrees per second). Pieces end on multiples of
// kSecondsArcPieceDeg, so each piece stays within one quarter of the circle.
// Returns false past the last piece and leaves startDeg and endDeg as they were.
inline bool secondsArcPiece(int newValue, int oldValue, int index, int& startDeg,
                            int& endDeg) {
  const int from = newValue * 6;
  const int to = oldValue * 6;
  const int first = from / kSecondsArcPieceDeg;
  int start = (first + index) * kSecondsArcPieceDeg;
  if (start < from) start = from;
  if (start >= to) return false;
  int end = (first + index + 1) * kSecondsArcPieceDeg;
  if (end > to) end = to;
  startDeg = start;
  endDeg = end;
  return true;
}

}  // namespace clocklogic
