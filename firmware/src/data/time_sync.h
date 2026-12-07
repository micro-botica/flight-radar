#pragma once

#include <stdint.h>

// Keeps the system clock right: reads the RTC (PCF85063A) at startup so the
// time is known without Wi-Fi, syncs via NTP once Wi-Fi is up and writes the
// NTP time back to the RTC. The zone is Europe/Amsterdam, so localtime()
// follows summer and winter time by itself.
class TimeSync {
 public:
  // Call after the I2C bus is started (displayInit does that).
  void begin();

  // Call from loop(). Starts NTP when Wi-Fi comes up, stores new NTP time.
  void update(bool wifiConnected);

  bool isRtcValid() const { return rtcRead_; }  // the RTC gave a usable time
  bool isNtpSynced() const { return ntpSynced_; }
  bool hasTime() const { return rtcRead_ || ntpSynced_; }

 private:
  bool readRtc();
  void writeRtc();

  bool rtcRead_ = false;
  bool ntpSynced_ = false;
  bool ntpStarted_ = false;
};
