#include "ota_web.h"

#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <esp_ota_ops.h>

#include "data/profile_web.h"
#include "fw_version.h"

namespace {

constexpr uint16_t kArduinoOtaPort = 3232;
// Multipart framing around the file in the request: boundaries and part
// headers. Generous, it only serves to refuse a far too large file early.
constexpr size_t kMultipartOverhead = 4096;
// Time for the success page to reach the browser before the restart.
constexpr uint32_t kRestartDelayMs = 1500;

void logProgress(int& lastPercent, size_t done, size_t total) {
  if (total == 0) return;
  int percent = static_cast<int>(done * 100 / total);
  if (percent > 100) percent = 100;
  if (percent / 10 == lastPercent / 10) return;
  lastPercent = percent;
  Serial.printf("OTA: %d%% (%u of %u bytes)\n", percent, (unsigned)done, (unsigned)total);
}

}  // namespace

void OtaWeb::update(WebServer& server, bool serverRunning, bool setupActive) {
  setupActive_ = setupActive;
  if (serverRunning && !attached_) attach(server);

  const bool wantArduinoOta = serverRunning && !setupActive;
  if (wantArduinoOta && !arduinoOtaRunning_) startArduinoOta();
  if (!wantArduinoOta && arduinoOtaRunning_) {
    ArduinoOTA.end();
    arduinoOtaRunning_ = false;
  }
  if (arduinoOtaRunning_) ArduinoOTA.handle();

  if (restartAt_ != 0 && (int32_t)(millis() - restartAt_) >= 0) {
    Serial.println("OTA: restarting into the new firmware");
    Serial.flush();
    ESP.restart();
  }
}

void OtaWeb::attach(WebServer& server) {
  server.on("/update", HTTP_GET, [this, &server]() { handlePage(server); });
  server.on(
      "/update", HTTP_POST, [this, &server]() { handleDone(server); },
      [this, &server]() { handleUpload(server); });
  attached_ = true;
}

// PlatformIO upload over the network. mDNS is already running for the
// profile web page under the same name, so ArduinoOTA only adds its service.
void OtaWeb::startArduinoOta() {
  ArduinoOTA.setHostname(ProfileWeb::kHostname);
  ArduinoOTA.setPort(kArduinoOtaPort);
  ArduinoOTA.setMdnsEnabled(false);
  ArduinoOTA.onStart([]() { Serial.println("OTA: PlatformIO upload started"); });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    static int lastPercent = -1;
    if (done == 0) lastPercent = -1;
    logProgress(lastPercent, done, total);
  });
  ArduinoOTA.onEnd([]() { Serial.println("OTA: PlatformIO upload done, restarting"); });
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("OTA: PlatformIO upload failed, error %u\n", (unsigned)error);
  });
  ArduinoOTA.begin();
  MDNS.enableArduino(kArduinoOtaPort);
  arduinoOtaRunning_ = true;
  Serial.printf("OTA: PlatformIO upload on %s.local port %u\n", ProfileWeb::kHostname,
                (unsigned)kArduinoOtaPort);
}

void OtaWeb::handlePage(WebServer& server) {
  String body;
  body += "<div class=\"card\"><div class=\"sub\">Installed version</div><strong>" +
          webEscape(FW_VERSION) + "</strong></div>";
  if (setupActive_) {
    body += "<div class=\"msg err\">Finish the setup on the board first.</div>";
  }
  body +=
      "<p>Download <strong>flight-radar-vX.Y.Z-update.bin</strong> from the "
      "<a href=\"https://github.com/micro-botica/flight-radar/releases\" "
      "style=\"color:#4ade80\">releases page</a> and choose it here. Your Wi-Fi and "
      "location profiles are kept.</p>"
      "<form method=\"post\" action=\"/update\" enctype=\"multipart/form-data\">"
      "<label>Firmware file</label>"
      "<input type=\"file\" name=\"firmware\" accept=\".bin\" required>"
      "<button class=\"primary\">Install</button><a class=\"btn\" href=\"/\">Cancel</a>"
      "</form>"
      "<p class=\"sub\">Sending takes up to a minute. The screen of the board stands "
      "still meanwhile and the board restarts when it is done. Do not close this "
      "page.</p>";
  server.send(200, "text/html; charset=utf-8", webPage("Firmware update", body));
}

void OtaWeb::fail(ota::Check check) { fail(String(ota::errorText(check))); }

void OtaWeb::fail(const String& message) {
  if (failed_) return;
  failed_ = true;
  error_ = message;
  if (Update.isRunning()) Update.abort();
  Serial.printf("OTA: upload refused: %s\n", message.c_str());
}

void OtaWeb::handleUpload(WebServer& server) {
  HTTPUpload& up = server.upload();
  switch (up.status) {
    case UPLOAD_FILE_START: {
      failed_ = false;
      error_ = "";
      fileVersion_ = "";
      received_ = 0;
      headerLen_ = 0;
      lastPercent_ = -1;
      expected_ = server.clientContentLength() > 0 ? (size_t)server.clientContentLength() : 0;
      Serial.printf("OTA: receiving %s (%u bytes with form data)\n", up.filename.c_str(),
                    (unsigned)expected_);
      if (setupActive_) {
        fail("Finish the setup on the board first.");
        return;
      }
      const ota::Check name = ota::checkFileName(up.filename.c_str());
      if (name != ota::Check::Ok) {
        fail(name);
        return;
      }
      const esp_partition_t* next = esp_ota_get_next_update_partition(nullptr);
      if (next == nullptr) {
        fail("This board has no room for an update.");
        return;
      }
      partitionSize_ = next->size;
      if (expected_ > partitionSize_ + kMultipartOverhead) {
        fail(ota::Check::TooLarge);
        return;
      }
      std::string version;
      if (ota::versionFromFileName(up.filename.c_str(), version)) {
        fileVersion_ = version.c_str();
        Serial.printf("OTA: from %s to %s\n", FW_VERSION, version.c_str());
      }
      return;
    }

    case UPLOAD_FILE_WRITE: {
      if (failed_) return;
      const uint8_t* data = up.buf;
      size_t len = up.currentSize;
      received_ += len;
      if (ota::checkSize(received_, partitionSize_) == ota::Check::TooLarge) {
        fail(ota::Check::TooLarge);
        return;
      }
      // The first bytes decide whether this is an app for this board. Keep
      // them until there are enough to check, then start writing.
      if (headerLen_ < ota::kHeaderBytes) {
        const size_t take = min(len, ota::kHeaderBytes - headerLen_);
        memcpy(header_ + headerLen_, data, take);
        headerLen_ += take;
        data += take;
        len -= take;
        if (headerLen_ < ota::kHeaderBytes) return;
        const ota::Check header = ota::checkHeader(header_, headerLen_);
        if (header != ota::Check::Ok) {
          fail(header);
          return;
        }
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
          fail(String("Could not start the update: ") + Update.errorString());
          return;
        }
        if (Update.write(header_, headerLen_) != headerLen_) {
          fail(String("Writing failed: ") + Update.errorString());
          return;
        }
      }
      if (len > 0 && Update.write(const_cast<uint8_t*>(data), len) != len) {
        fail(String("Writing failed: ") + Update.errorString());
        return;
      }
      logProgress(lastPercent_, received_, expected_);
      return;
    }

    case UPLOAD_FILE_END: {
      if (failed_) return;
      if (headerLen_ < ota::kHeaderBytes) {
        fail(ota::Check::TooSmall);
        return;
      }
      // end(true): the image is complete even though its size was unknown.
      // This also checks the image and marks it to start at the next boot.
      if (!Update.end(true)) {
        fail(String("The firmware file is damaged: ") + Update.errorString());
        return;
      }
      Serial.printf("OTA: %u bytes written\n", (unsigned)received_);
      return;
    }

    case UPLOAD_FILE_ABORTED:
      fail("The upload was interrupted. Try again.");
      return;
  }
}

void OtaWeb::handleDone(WebServer& server) {
  const bool ok = !failed_ && received_ > 0 && !Update.isRunning() && !Update.hasError();
  String body;
  if (ok) {
    String version = fileVersion_.length() ? fileVersion_ : String("the new firmware");
    body = "<div class=\"msg\">Update installed. The board now restarts with " +
           webEscape(version) + ". This page goes back to the overview in 20 seconds.</div>"
           "<meta http-equiv=\"refresh\" content=\"20;url=/\">";
    server.send(200, "text/html; charset=utf-8", webPage("Firmware update", body));
    restartAt_ = millis() + kRestartDelayMs;
    if (restartAt_ == 0) restartAt_ = 1;
  } else {
    String message = error_.length() ? error_ : String("Choose a firmware file.");
    body = "<div class=\"msg err\">" + webEscape(message) + "</div>"
           "<p>Nothing was changed, the board keeps running " + webEscape(FW_VERSION) + ".</p>"
           "<a class=\"btn primary\" href=\"/update\">Try again</a><a class=\"btn\" href=\"/\">Back</a>";
    server.send(400, "text/html; charset=utf-8", webPage("Update failed", body));
    if (Update.isRunning()) Update.abort();
  }
  // Ready for the next request.
  failed_ = false;
  error_ = "";
  received_ = 0;
  headerLen_ = 0;
}
