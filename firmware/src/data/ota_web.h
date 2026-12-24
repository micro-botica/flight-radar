#pragma once

#include <Arduino.h>
#include <WebServer.h>

#include <functional>

#include "data/ota_core.h"

// Firmware updates over Wi-Fi (issue #25): http://flightradar.local/update
// takes the flight-radar-vX.Y.Z-update.bin of a release and writes it to the
// free app partition. The board restarts with the new version, settings are
// kept. UpdateGuard then decides whether the new version may stay.
//
// The page and the upload need a browser that entered the PIN of the board
// (#200). The file is the plain body of the POST, not a form: that way the
// login, the size and the header are checked here before a byte goes to flash,
// and this class can stop waiting when the sender goes silent. The core's own
// form reader waits forever in that case.
//
// PlatformIO uses the same page (scripts/upload_wifi.py), so there is no
// second way in: ArduinoOTA is not used.
class OtaWeb : public RequestHandler {
 public:
  // Before the first byte is written, and when the upload failed. After
  // onBegin() either onFailed() follows or the board restarts.
  void onBegin(std::function<void()> callback) { begin_ = callback; }
  void onProgress(std::function<void(int percent)> callback) { progress_ = callback; }
  void onFailed(std::function<void()> callback) { failed_ = callback; }

  // Adds the page to the server. Call once from setup().
  void begin(WebServer& server);
  // While the setup portal runs nothing can be installed.
  void setSetupActive(bool active) { setupActive_ = active; }

  // RequestHandler, called by the WebServer.
  bool canHandle(HTTPMethod method, String uri) override;
  bool canRaw(String uri) override;
  void raw(WebServer& server, String uri, HTTPRaw& raw) override;
  bool handle(WebServer& server, HTTPMethod method, String uri) override;

 private:
  void sendPage(WebServer& server);
  // Handles the whole body of the upload. False: refused, see refuse().
  bool receive(WebServer& server, HTTPRaw& raw);
  // Writes the body to flash. Returns an empty text when it is installed. `left`
  // is what still has to come in, 0 when the sender stopped.
  String install(WiFiClient& client, size_t size, uint8_t* buffer, size_t bufferSize,
                 size_t& left);
  // Reads the next piece of the body, 0 when the sender stopped.
  size_t readSome(WiFiClient& client, uint8_t* buffer, size_t size);
  // Takes in the rest of the body, otherwise the browser shows a broken
  // connection instead of the reason for a refusal.
  void drain(WiFiClient& client, uint8_t* buffer, size_t bufferSize, size_t left);
  bool refuse(int code, const String& message);

  std::function<void()> begin_;
  std::function<void(int)> progress_;
  std::function<void()> failed_;
  bool setupActive_ = false;

  // The answer to the POST, made in raw() and sent in handle().
  int code_ = 0;
  String message_;
};
