#ifdef ARDUINO

#include "setup_portal.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_random.h>

#include "portal_pages.h"

static DNSServer dns;
static WebServer server(80);
static std::vector<PortalNetwork> lastScan;
static portal::PortalScan scan;
static SetupResult pending;
static bool finished = false;
// When the done page was sent; the portal closes kCloseDelayMs later.
static uint32_t finishedAt = 0;
// Time for the phone to receive the done page before the access point goes.
// Waited for without blocking, so the screen keeps animating (#190).
static constexpr uint32_t kCloseDelayMs = 500;

void SetupPortal::begin(DoneCallback onDone) {
  onDone_ = onDone;
  finished = false;

  WiFi.persistent(false);  // no flash writes, see ArduinoWifiDriver::init()
  WiFi.mode(WIFI_AP_STA);  // STA stays on so we can scan while in AP mode
  uint8_t mac[6];
  WiFi.macAddress(mac);
  apName_ = portal::apName(mac);

  // A public-looking address instead of the default 192.168.4.1: Android
  // ignores captive portals whose DNS answer is a private address.
  const uint8_t* ip = portal::kApIp;
  IPAddress apIp(ip[0], ip[1], ip[2], ip[3]);
  if (!WiFi.softAPConfig(apIp, apIp, IPAddress(255, 255, 255, 0))) {
    Serial.println("Setup portal: softAPConfig failed, using the default address");
  }
  // A new WPA2 password every time the portal starts, from the hardware
  // random number generator. It is truly random here because the radio is
  // already on (WiFi.mode above). The password is shown on the screen and in
  // the QR code, never in the serial log.
  password_ = portal::makePassword([]() { return esp_random(); });
  if (!WiFi.softAP(apName_.c_str(), password_.c_str())) {
    Serial.println("Setup portal: starting the access point failed");
  }
  delay(100);
  address_ = WiFi.softAPIP().toString().c_str();
  url_ = portal::portalUrl(address_);

  // Answer every DNS lookup with our own address: phones then detect the
  // captive portal and open the setup page by themselves. A short TTL keeps
  // phones from caching these fake answers after setup.
  dns.setTTL(1);
  dns.start(53, "*", WiFi.softAPIP());

  server.on("/", [this]() { handleRoot(); });
  server.on("/save", HTTP_POST, [this]() { handleSave(); });
  // Connectivity checks of Android, iOS, Windows and Firefox: redirecting
  // them tells the system there is a captive portal.
  for (const char* path : portal::kProbePaths) {
    server.on(path, [this]() { handleRedirect(); });
  }
  server.onNotFound([this]() { handleRedirect(); });  // any other host or path
  server.begin();

  lastScan.clear();
  scan.begin();  // Runs in the background, see updateScan()
  active_ = true;
  Serial.printf("Setup portal: %s at %s, with a password\n", apName_.c_str(), url_.c_str());
}

void SetupPortal::updateScan() {
  if (scan.shouldStart(millis())) {
    // Also "running" when the Wi-Fi manager was still scanning: then its
    // result is used.
    scan.started(WiFi.scanNetworks(true /* async */) != WIFI_SCAN_FAILED, millis());
    return;
  }
  if (!scan.active()) return;
  const int n = WiFi.scanComplete();
  if (!scan.finished(n, millis())) return;
  std::vector<PortalNetwork> raw;
  for (int i = 0; i < n; i++) {
    raw.push_back({WiFi.SSID(i).c_str(), WiFi.RSSI(i)});
  }
  WiFi.scanDelete();
  lastScan = portal::cleanScan(raw);
  Serial.printf("Setup portal: %u networks found\n", (unsigned)lastScan.size());
}

// Never from the phone's cache: the list changes with every scan.
void SetupPortal::sendPage(int code, const std::string& html) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "text/html", html.c_str());
}

void SetupPortal::handleRoot() {
  if (server.method() == HTTP_GET && server.hasArg("rescan")) {
    if (!scan.active()) scan.begin();
    // Without "rescan" in the address, so reloading does not scan again.
    server.sendHeader("Location", "/");
    server.send(303);
    return;
  }
  sendPage(200, scan.active() ? portal::scanPage(apName_) : portal::setupPage(lastScan));
}

void SetupPortal::handleSave() {
  SetupResult in{server.arg("ssid").c_str(), server.arg("password").c_str(),
                 server.arg("postcode").c_str(), server.arg("name").c_str()};
  SetupResult clean;
  const portal::FormError error = portal::validate(in, clean);
  if (!error.ok()) {
    sendPage(400, portal::setupPage(lastScan, error, in));
    return;
  }
  server.send(200, "text/html", portal::donePage(clean.ssid).c_str());
  pending = clean;
  finished = true;  // acted on in update(), after the response went out
  finishedAt = millis();
}

void SetupPortal::handleRedirect() {
  server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
  server.sendHeader("Pragma", "no-cache");
  server.sendHeader("Expires", "-1");
  server.sendHeader("Location", url_.c_str(), true);
  server.send(302, "text/plain", "");
}

void SetupPortal::update() {
  if (!active_) return;
  dns.processNextRequest();
  server.handleClient();
  updateScan();
  if (finished && millis() - finishedAt >= kCloseDelayMs) {
    finished = false;
    scan.stop();
    server.stop();
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    active_ = false;
    password_.clear();  // the access point is gone, the password is of no use
    if (onDone_) onDone_(pending);
  }
}

#endif  // ARDUINO
