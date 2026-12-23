#pragma once

#include <Arduino.h>
#include <WebServer.h>

#include "data/ota_core.h"

// Firmware updates over Wi-Fi (issue #25), two ways:
//
// - Web upload: the page http://flightradar.local/update takes the
//   flight-radar-vX.Y.Z-update.bin of a release and writes it to the free app
//   partition. The board restarts with the new version, settings are kept.
// - PlatformIO: `pio run -e waveshare_s3_lcd_21_ota -t upload` sends a local
//   build over the network (ArduinoOTA, UDP port 3232).
//
// Both only run while the board is on the home network (the profile web page
// is up), never while the setup portal runs its own access point. Like the
// profile page there is no login: anyone on the same network can update.
class OtaWeb {
 public:
  // Call regularly from loop(), after the profile web page's update(). Adds
  // the /update page to that server once, and starts or stops the PlatformIO
  // receiver together with it.
  void update(WebServer& server, bool serverRunning, bool setupActive);

 private:
  void attach(WebServer& server);
  void handlePage(WebServer& server);
  void handleUpload(WebServer& server);
  void handleDone(WebServer& server);
  void fail(ota::Check check);
  void fail(const String& message);
  void startArduinoOta();

  bool attached_ = false;
  bool arduinoOtaRunning_ = false;
  bool setupActive_ = false;

  // State of the upload in progress.
  bool failed_ = false;
  String error_;
  String fileVersion_;
  size_t partitionSize_ = 0;
  size_t received_ = 0;
  size_t expected_ = 0;  // Content-Length of the request, a little more than the file
  int lastPercent_ = -1;
  uint8_t header_[ota::kHeaderBytes];
  size_t headerLen_ = 0;

  uint32_t restartAt_ = 0;  // millis() to restart after a successful update
};
