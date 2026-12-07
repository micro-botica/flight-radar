#pragma once

// Pure time logic for the PCF85063A real-time clock, without hardware access
// so it can be tested on a PC. The RTC always stores UTC. The local time zone
// is applied by the C library through the TZ rule below.

#include <stdint.h>

// Europe/Amsterdam including summer time: CET in winter, CEST from the last
// Sunday of March 02:00 until the last Sunday of October 03:00.
constexpr const char* kTimeZoneAmsterdam = "CET-1CEST,M3.5.0,M10.5.0/3";

// Calendar date and time as stored in the RTC (UTC).
struct RtcTime {
  int year = 2000;  // full year, 2000..2099
  int month = 1;    // 1..12
  int day = 1;      // 1..31
  int hour = 0;     // 0..23
  int minute = 0;   // 0..59
  int second = 0;   // 0..59
};

namespace timecore {

constexpr uint8_t kRtcAddress = 0x51;
constexpr uint8_t kRegSeconds = 0x04;  // seconds, minutes, hours, days, weekday, months, years
constexpr int kRegCount = 7;
constexpr uint8_t kOscillatorStopBit = 0x80;  // in the seconds register
// Anything before this (1 Jan 2024) means the clock was never set.
constexpr int64_t kMinPlausibleEpoch = 1704067200;

inline uint8_t toBcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
inline int fromBcd(uint8_t b) { return (b >> 4) * 10 + (b & 0x0F); }

// Days since 1970-01-01 for a civil date (proleptic Gregorian).
inline int64_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int yoe = (int)(y - era * 400);
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

inline int64_t toEpoch(const RtcTime& t) {
  return daysFromCivil(t.year, t.month, t.day) * 86400 + t.hour * 3600 +
         t.minute * 60 + t.second;
}

inline RtcTime fromEpoch(int64_t epoch) {
  int64_t days = epoch / 86400;
  int64_t rem = epoch % 86400;
  if (rem < 0) {
    rem += 86400;
    days--;
  }
  days += 719468;
  const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
  const int doe = (int)(days - era * 146097);
  const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int mp = (5 * doy + 2) / 153;
  RtcTime t;
  t.day = doy - (153 * mp + 2) / 5 + 1;
  t.month = mp < 10 ? mp + 3 : mp - 9;
  t.year = (int)(yoe + era * 400) + (t.month <= 2);
  t.hour = (int)(rem / 3600);
  t.minute = (int)(rem % 3600 / 60);
  t.second = (int)(rem % 60);
  return t;
}

// Day of week, 0 = Sunday, as the RTC expects.
inline int weekday(const RtcTime& t) {
  int64_t d = daysFromCivil(t.year, t.month, t.day);
  return (int)(((d % 7) + 11) % 7);  // 1970-01-01 was a Thursday (4)
}

// Fill the 7 bytes written at register 0x04.
inline void encodeRtc(const RtcTime& t, uint8_t out[kRegCount]) {
  out[0] = toBcd(t.second);  // oscillator stop flag is cleared by the write
  out[1] = toBcd(t.minute);
  out[2] = toBcd(t.hour);
  out[3] = toBcd(t.day);
  out[4] = (uint8_t)weekday(t);
  out[5] = toBcd(t.month);
  out[6] = toBcd(t.year - 2000);
}

// Decode the 7 bytes read from register 0x04. Returns false when the clock
// lost power (oscillator stop flag) or the values are out of range.
inline bool decodeRtc(const uint8_t in[kRegCount], RtcTime& t) {
  if (in[0] & kOscillatorStopBit) return false;
  t.second = fromBcd(in[0] & 0x7F);
  t.minute = fromBcd(in[1] & 0x7F);
  t.hour = fromBcd(in[2] & 0x3F);
  t.day = fromBcd(in[3] & 0x3F);
  t.month = fromBcd(in[5] & 0x1F);
  t.year = 2000 + fromBcd(in[6]);
  if (t.second > 59 || t.minute > 59 || t.hour > 23) return false;
  if (t.month < 1 || t.month > 12 || t.day < 1 || t.day > 31) return false;
  return toEpoch(t) >= kMinPlausibleEpoch;
}

}  // namespace timecore
