#include "time_sync.h"

#include <Arduino.h>
#include <Wire.h>
#include <esp_sntp.h>
#include <sys/time.h>
#include <time.h>

#include "time_core.h"

static volatile bool ntpUpdated = false;

static void onNtpSync(struct timeval*) { ntpUpdated = true; }

bool TimeSync::readRtc() {
  Wire.beginTransmission(timecore::kRtcAddress);
  Wire.write(timecore::kRegSeconds);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)timecore::kRtcAddress, timecore::kRegCount) !=
      timecore::kRegCount) {
    return false;
  }
  uint8_t raw[timecore::kRegCount];
  for (int i = 0; i < timecore::kRegCount; i++) raw[i] = Wire.read();
  RtcTime t;
  if (!timecore::decodeRtc(raw, t)) return false;
  struct timeval tv = {(time_t)timecore::toEpoch(t), 0};
  settimeofday(&tv, nullptr);
  return true;
}

void TimeSync::writeRtc() {
  uint8_t raw[timecore::kRegCount];
  timecore::encodeRtc(timecore::fromEpoch((int64_t)time(nullptr)), raw);
  Wire.beginTransmission(timecore::kRtcAddress);
  Wire.write(timecore::kRegSeconds);
  Wire.write(raw, timecore::kRegCount);
  if (Wire.endTransmission() != 0) Serial.println("Time: RTC write failed");
}

void TimeSync::begin() {
  setenv("TZ", kTimeZoneAmsterdam, 1);
  tzset();
  rtcRead_ = readRtc();
  if (rtcRead_) {
    struct tm lt;
    time_t now = time(nullptr);
    localtime_r(&now, &lt);
    Serial.printf("Time: RTC %04d-%02d-%02d %02d:%02d:%02d local\n",
                  lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour,
                  lt.tm_min, lt.tm_sec);
  } else {
    Serial.println("Time: RTC not set, waiting for NTP");
  }
}

void TimeSync::update(bool wifiConnected) {
  if (wifiConnected && !ntpStarted_) {
    ntpStarted_ = true;
    sntp_set_time_sync_notification_cb(onNtpSync);
    configTzTime(kTimeZoneAmsterdam, "pool.ntp.org", "time.google.com");
  }
  // The SNTP client repeats the sync by itself (hourly by default), so the
  // RTC is refreshed every time.
  if (ntpUpdated) {
    ntpUpdated = false;
    ntpSynced_ = true;
    writeRtc();
    Serial.println("Time: NTP synced, RTC updated");
  }
}
