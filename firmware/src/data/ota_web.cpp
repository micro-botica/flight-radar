#include "ota_web.h"

#include <Update.h>
#include <esp_ota_ops.h>

#include "data/profile_web.h"
#include "data/update_guard.h"
#include "data/web_pin.h"
#include "fw_version.h"

namespace {

constexpr const char* kPath = "/update";
// Give up when the sender is silent this long: a phone that left the Wi-Fi
// does not close the connection.
constexpr uint32_t kStallMs = 15000;
// Time for the answer to reach the browser before the restart.
constexpr uint32_t kRestartDelayMs = 1500;
// Update needs one block of 4 kB, Wi-Fi and the screen need the rest.
constexpr uint32_t kMinFreeHeap = 24 * 1024;
constexpr uint32_t kMinBlock = 8 * 1024;

// Sends the file as the body of the request, with the progress in the page.
// Asks for the page first: after a restart of the board the login is gone,
// and it is better to find out before 1.5 MB is on its way.
const char kScript[] =
    "<script>"
    "const f=document.getElementById('f'),b=document.getElementById('b'),"
    "m=document.getElementById('m');"
    "function say(t,bad){m.textContent=t;m.className=bad?'msg err':'msg';m.hidden=false}"
    "function fail(t){say(t,true);b.disabled=false}"
    "b.onclick=async()=>{const file=f.files[0];"
    "if(!file){fail('Choose a file first.');return}"
    "if(file.size>+b.dataset.max){fail('This file is too large for this board.');return}"
    "b.disabled=true;say('Starting...');"
    "try{const r=await fetch('/update',{redirect:'manual',cache:'no-store'});"
    "if(!r.ok){location='/login?next=/update';return}}"
    "catch(e){fail('The board does not answer.');return}"
    "const x=new XMLHttpRequest();x.open('POST','/update');"
    "x.setRequestHeader('Content-Type','application/octet-stream');"
    "x.upload.onprogress=e=>say('Sending: '+Math.floor(100*e.loaded/e.total)+'%');"
    "x.onload=()=>{if(x.status==401){location='/login?next=/update';return}"
    "if(x.status!=200){fail(x.responseText);return}"
    "say(x.responseText);setTimeout(()=>{location='/'},30000)};"
    "x.onerror=()=>fail('The connection was lost. If the board does not restart by itself, "
    "the old version is still there. Try again.');"
    "x.send(file)}"
    "</script>";

}  // namespace

void OtaWeb::begin(WebServer& server) { server.addHandler(this); }

bool OtaWeb::canHandle(HTTPMethod method, String uri) {
  return uri == kPath && (method == HTTP_GET || method == HTTP_POST);
}

bool OtaWeb::canRaw(String uri) { return uri == kPath; }

// The server calls this with RAW_START when the headers are in and before it
// reads the body. We read the body here and then tell the server that it is
// all in, so it goes straight to handle().
void OtaWeb::raw(WebServer& server, String, HTTPRaw& raw) {
  if (raw.status != RAW_START) return;
  receive(server, raw);
  raw.totalSize = SIZE_MAX;
}

bool OtaWeb::handle(WebServer& server, HTTPMethod method, String) {
  const bool loggedIn = webPinAuthorized(server);
  if (method == HTTP_GET) {
    if (loggedIn) {
      sendPage(server);
    } else {
      server.sendHeader("Location", String("/login?next=") + kPath);
      server.send(303);
    }
    return true;
  }
  // No answer from raw(): the request was a form, which is not used here.
  if (code_ == 0) refuse(loggedIn ? 400 : 401, "Use the update page to install a file.");
  const bool restart = code_ == 200;
  server.send(code_, "text/plain; charset=utf-8", message_);
  code_ = 0;
  message_ = String();
  if (restart) {
    Serial.println("OTA: restarting into the new firmware");
    delay(kRestartDelayMs);
    ESP.restart();
  }
  return true;
}

void OtaWeb::sendPage(WebServer& server) {
  const esp_partition_t* target = esp_ota_get_next_update_partition(nullptr);
  String body;
  if (updateguard::rolledBack()) {
    body += "<div class=\"msg err\">The last update did not work. The board went back to the "
            "version before it.</div>";
  }
  body += "<div class=\"card\"><div class=\"sub\">Installed version</div><strong>" +
          webEscape(FW_VERSION) + "</strong></div>";
  body +=
      "<p>Download <strong>flight-radar-vX.Y.Z-update.bin</strong> from the "
      "<a href=\"https://github.com/micro-botica/flight-radar/releases\" "
      "style=\"color:#4ade80\">releases page</a> and choose it here. Your Wi-Fi and "
      "location profiles are kept.</p>"
      "<label>Firmware file</label>"
      "<input type=\"file\" id=\"f\" accept=\".bin\">"
      "<div id=\"m\" hidden></div>"
      "<button class=\"primary\" id=\"b\" data-max=\"" +
      String((unsigned)(target != nullptr ? target->size : 0)) +
      "\">Install</button><a class=\"btn\" href=\"/\">Cancel</a>"
      "<p class=\"sub\">Sending takes up to a minute. Keep this page open and the board "
      "plugged in, also for a minute after it restarted: it then checks the new version, and "
      "goes back to the old one when that does not work.</p>";
  body += kScript;
  server.send(200, "text/html; charset=utf-8", webPage("Firmware update", body));
}

bool OtaWeb::refuse(int code, const String& message) {
  code_ = code;
  message_ = message;
  return false;
}

size_t OtaWeb::readSome(WiFiClient& client, uint8_t* buffer, size_t size) {
  const uint32_t start = millis();
  while (millis() - start < kStallMs) {
    if (client.available() > 0) {
      const int n = client.read(buffer, size);
      if (n > 0) return static_cast<size_t>(n);
    }
    if (!client.connected()) return 0;
    delay(2);
  }
  return 0;
}

void OtaWeb::drain(WiFiClient& client, uint8_t* buffer, size_t bufferSize, size_t left) {
  while (left > 0) {
    const size_t n = readSome(client, buffer, min(left, bufferSize));
    if (n == 0) return;
    left -= n;
  }
}

bool OtaWeb::receive(WebServer& server, HTTPRaw& raw) {
  // First of all, before anything of the body is read. The connection closes
  // after the answer, so nobody without the PIN can keep the board busy.
  if (!webPinAuthorized(server)) {
    Serial.println("OTA: upload without login refused");
    return refuse(401, "Log in first.");
  }
  const esp_partition_t* target = esp_ota_get_next_update_partition(nullptr);
  if (target == nullptr) return refuse(500, "This board has no room for an update.");
  const int length = server.clientContentLength();
  const size_t size = length > 0 ? static_cast<size_t>(length) : 0;
  const ota::Check check = ota::checkSize(size, target->size);
  if (check != ota::Check::Ok) return refuse(400, ota::errorText(check));

  WiFiClient client = server.client();
  if (setupActive_) {
    drain(client, raw.buf, sizeof(raw.buf), size);
    return refuse(409, "Finish the setup on the board first.");
  }
  // The other partition still holds the version to go back to.
  if (updateguard::pending()) {
    drain(client, raw.buf, sizeof(raw.buf), size);
    return refuse(409, "The board is still checking the version it just got. Try again in two "
                       "minutes.");
  }

  Serial.printf("OTA: receiving %u bytes for %s\n", (unsigned)size, target->label);
  if (begin_) begin_();
  size_t left = size;
  const String error = install(client, size, raw.buf, sizeof(raw.buf), left);
  if (error.length() == 0) {
    Serial.printf("OTA: %u bytes written\n", (unsigned)size);
    code_ = 200;
    message_ = "Installed. The board restarts now. This page goes back to the overview in half a "
               "minute.";
    return true;
  }
  if (Update.isRunning()) Update.abort();
  Serial.printf("OTA: upload refused: %s\n", error.c_str());
  drain(client, raw.buf, sizeof(raw.buf), left);
  if (failed_) failed_();
  return refuse(400, error + " The board keeps running " + FW_VERSION + ".");
}

String OtaWeb::install(WiFiClient& client, size_t size, uint8_t* buffer, size_t bufferSize,
                       size_t& left) {
  static const char* const kInterrupted = "The upload was interrupted.";
  // The first bytes decide whether this is an app for this board.
  size_t have = 0;
  while (have < ota::kHeaderBytes) {
    const size_t n = readSome(client, buffer + have, min(left, bufferSize - have));
    if (n == 0) {
      left = 0;
      return kInterrupted;
    }
    have += n;
    left -= n;
  }
  const ota::Check header = ota::checkHeader(buffer, have);
  if (header != ota::Check::Ok) return ota::errorText(header);

  uint32_t lowestHeap = ESP.getFreeHeap();
  Serial.printf("OTA: free heap %u, largest block %u\n", (unsigned)lowestHeap,
                (unsigned)ESP.getMaxAllocHeap());
  if (lowestHeap < kMinFreeHeap || ESP.getMaxAllocHeap() < kMinBlock) {
    return "The board has too little free memory now. Restart it and try again.";
  }
  if (!Update.begin(size)) return String("Could not start: ") + Update.errorString() + ".";

  int lastPercent = -1;
  for (;;) {
    if (Update.write(buffer, have) != have) {
      return String("Writing failed: ") + Update.errorString() + ".";
    }
    lowestHeap = min(lowestHeap, ESP.getFreeHeap());
    const int percent = static_cast<int>(static_cast<uint64_t>(size - left) * 100 / size);
    if (percent != lastPercent) {
      if (percent / 10 != lastPercent / 10) Serial.printf("OTA: %d%%\n", percent);
      lastPercent = percent;
      if (progress_) progress_(percent);
    }
    if (left == 0) break;
    have = readSome(client, buffer, min(left, bufferSize));
    if (have == 0) {
      left = 0;
      return kInterrupted;
    }
    left -= have;
  }
  Serial.printf("OTA: lowest free heap %u\n", (unsigned)lowestHeap);
  // Checks the checksum and the SHA-256 of the image in flash, and only then
  // makes it the one to start.
  if (!Update.end()) return "The file is damaged. Download it again.";
  return String();
}
