// Host-side tests for WifiManager using a fake driver and clock.
#include <stdio.h>
#include <string.h>

#include "../src/data/geocoder_core.h"
#include "../src/data/time_core.h"
#include "../src/data/wifi_manager.h"
#include "../src/setup/portal_core.h"
#include "../src/setup/portal_pages.h"
#include "../src/ui/clock_logic.h"
#include "../src/ui/navigation_logic.h"
#include "../src/ui/radar_logic.h"

static int failures = 0;
#define CHECK(cond)                                                  \
  do {                                                               \
    if (!(cond)) {                                                   \
      printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
      failures++;                                                    \
    }                                                                \
  } while (0)

struct FakeClock : WifiClock {
  uint32_t now = 0;
  uint32_t millis() override { return now; }
};

struct ScanEntry {
  std::string ssid;
  int rssi;
};

struct FakeDriver : WifiDriver {
  std::vector<ScanEntry> air;  // networks in range
  bool scanRunning = false;
  bool connected = false;
  bool autoJoin = true;  // joining a network in range succeeds at once
  int currentRssi = -50;
  int scansStarted = 0;
  std::string lastSsid, lastPassword;

  void init() override {}
  void disconnect() override { connected = false; }
  void startScan() override { scansStarted++; }
  int scanComplete() override {
    return scanRunning ? kScanRunning : (int)air.size();
  }
  std::string scanSsid(int i) override { return air[i].ssid; }
  int scanRssi(int i) override { return air[i].rssi; }
  void scanDelete() override {}
  void connect(const std::string& ssid, const std::string& pw) override {
    lastSsid = ssid;
    lastPassword = pw;
    if (autoJoin) connected = true;
  }
  bool isConnected() override { return connected; }
  int rssi() override { return currentRssi; }
  std::string localIp() override { return "192.168.1.50"; }
  void log(const std::string&) override {}
};

struct Fixture {
  FakeDriver driver;
  FakeClock clock;
  WifiManager wifi{driver, clock};
};

static void testConnectsToStrongestKnown() {
  puts("connects to the strongest known network");
  Fixture f;
  f.driver.air = {{"home", -70}, {"office", -40}, {"stranger", -20}};
  f.wifi.setNetworks({{"home", "hp"}, {"office", "op"}});
  f.wifi.begin();
  f.wifi.update();  // scan result -> connect
  CHECK(f.driver.lastSsid == "office");
  CHECK(f.driver.lastPassword == "op");
  f.wifi.update();  // connected
  WifiStatus s = f.wifi.status();
  CHECK(s.state == WifiState::Connected);
  CHECK(s.ssid == "office");
  CHECK(s.rssi == -50);
  CHECK(s.reconnects == 0);
  CHECK(f.wifi.isConnected());
}

static void testWaitsForScan() {
  puts("waits while the scan is running");
  Fixture f;
  f.driver.air = {{"home", -60}};
  f.driver.scanRunning = true;
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Scanning);
  f.driver.scanRunning = false;
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Connecting);
}

static void testBackoffDoublesToMax() {
  puts("backoff goes from 2 s up to 60 s and resets after connecting");
  Fixture f;
  f.driver.air = {};  // router off
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::NoNetwork);

  const uint32_t expected[] = {2000, 4000, 8000, 16000, 32000, 60000, 60000};
  for (uint32_t delay : expected) {
    int before = f.driver.scansStarted;
    f.clock.now += delay - 1;
    f.wifi.update();
    CHECK(f.driver.scansStarted == before);  // not yet
    f.clock.now += 1;
    f.wifi.update();
    CHECK(f.driver.scansStarted == before + 1);  // retried after `delay`
    f.wifi.update();  // scan finds nothing again
    CHECK(f.wifi.status().state == WifiState::NoNetwork);
  }
  CHECK(f.wifi.status().reconnects == 7);

  // Router comes back: connect and reset the backoff.
  f.driver.air = {{"home", -55}};
  f.clock.now += 60000;
  f.wifi.update();  // rescan starts
  f.wifi.update();  // connect
  f.wifi.update();  // connected
  CHECK(f.wifi.status().state == WifiState::Connected);

  // Lose it again: first retry is back at 2 s.
  f.driver.connected = false;
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Disconnected);
  int before = f.driver.scansStarted;
  f.clock.now += 2000;
  f.wifi.update();
  CHECK(f.driver.scansStarted == before + 1);
}

static void testReconnectsAfterRouterCycle() {
  puts("reconnects after the router is switched off and on");
  Fixture f;
  f.driver.air = {{"home", -55}};
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  f.wifi.update();
  f.wifi.update();
  CHECK(f.wifi.isConnected());

  f.driver.air = {};
  f.driver.connected = false;
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Disconnected);
  f.clock.now += 2000;
  f.wifi.update();  // rescan
  f.wifi.update();  // nothing found
  CHECK(f.wifi.status().state == WifiState::NoNetwork);

  f.driver.air = {{"home", -55}};
  f.clock.now += 4000;
  f.wifi.update();  // rescan
  f.wifi.update();  // connect
  f.wifi.update();  // connected
  CHECK(f.wifi.isConnected());
  CHECK(f.wifi.status().reconnects == 2);
}

static void testConnectTimeout() {
  puts("a join attempt that never succeeds times out");
  Fixture f;
  f.driver.autoJoin = false;
  f.driver.air = {{"home", -55}};
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Connecting);
  f.clock.now += WifiManager::kConnectTimeoutMs;
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Connecting);  // not yet (> only)
  f.clock.now += 1;
  f.wifi.update();
  CHECK(f.wifi.status().state == WifiState::Disconnected);
}

static void testRoamsToStrongerAfterRescan() {
  puts("picks up a stronger known network after a rescan");
  Fixture f;
  f.driver.air = {{"home", -80}};
  f.wifi.setNetworks({{"home", "hp"}, {"office", "op"}});
  f.wifi.begin();
  f.wifi.update();
  f.wifi.update();
  CHECK(f.wifi.status().ssid == "home");

  // Drop the link; at the rescan "office" is now stronger.
  f.driver.air = {{"home", -80}, {"office", -45}};
  f.driver.connected = false;
  f.wifi.update();
  f.clock.now += 2000;
  f.wifi.update();  // rescan
  f.wifi.update();  // connect
  f.wifi.update();  // connected
  CHECK(f.wifi.status().ssid == "office");
  CHECK(f.wifi.isConnected());
}

static void testFallbackToSecrets() {
  puts("falls back to WIFI_SSID and WIFI_PASSWORD when no networks are set");
  Fixture f;
  f.driver.air = {{"fallback-ssid", -60}};
  f.wifi.begin();
  f.wifi.update();
  CHECK(f.driver.lastSsid == "fallback-ssid");
  CHECK(f.driver.lastPassword == "fallback-pass");
}

static void testConfiguredNetworksBeatFallback() {
  puts("configured networks take precedence over the fallback");
  Fixture f;
  f.driver.air = {{"fallback-ssid", -30}, {"home", -70}};
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  f.wifi.update();
  CHECK(f.driver.lastSsid == "home");
}

static void testStatusBeforeBeginAndRssi() {
  puts("status() before begin and RSSI updates while connected");
  Fixture f;
  WifiStatus s = f.wifi.status();
  CHECK(s.state == WifiState::Idle);
  CHECK(s.ssid.empty());
  CHECK(s.reconnects == 0);

  f.driver.air = {{"home", -55}};
  f.wifi.setNetworks({{"home", "hp"}});
  f.wifi.begin();
  CHECK(f.wifi.status().state == WifiState::Scanning);
  f.wifi.update();
  f.wifi.update();
  f.driver.currentRssi = -63;
  f.wifi.update();
  CHECK(f.wifi.status().rssi == -63);
}

static void testPortalApName() {
  const uint8_t mac[6] = {0x10, 0x20, 0x30, 0x40, 0xAB, 0x0F};
  CHECK(portal::apName(mac) == "Radar-AB0F");
}

static void testPortalQrPayload() {
  CHECK(portal::wifiQrPayload("Radar-AB0F") == "WIFI:T:nopass;S:Radar-AB0F;;");
  CHECK(portal::escapeWifiField("a;b:c") == "a\\;b\\:c");
}

static void testPortalCleanScan() {
  std::vector<PortalNetwork> raw = {
      {"Home", -70}, {"", -40}, {"Cafe", -50}, {"Home", -60}};
  auto out = portal::cleanScan(raw);
  CHECK(out.size() == 2);
  CHECK(out[0].ssid == "Cafe");
  CHECK(out[1].ssid == "Home" && out[1].rssi == -60);
  CHECK(portal::signalBars(-50) == 4 && portal::signalBars(-90) == 0);
}

static void testPortalPostcode() {
  CHECK(portal::normalizePostcode("1234ab") == "1234 AB");
  CHECK(portal::normalizePostcode(" 1234 AB ") == "1234 AB");
  CHECK(portal::normalizePostcode("0123 AB").empty());
  CHECK(portal::normalizePostcode("12345").empty());
  CHECK(portal::normalizePostcode("1234 A1").empty());
}

static void testPortalValidate() {
  SetupResult out;
  CHECK(portal::validate({"Net", "password1", "1234ab", ""}, out).empty());
  CHECK(out.postcode == "1234 AB" && out.profileName == "Home");
  CHECK(portal::validate({"", "", "1234 AB", "x"}, out) != "");
  CHECK(portal::validate({"Net", "short", "1234 AB", "x"}, out) != "");
  CHECK(portal::validate({"Net", "", "1234 AB", "x"}, out).empty());  // open
  CHECK(portal::validate({"Net", "", "nope", "x"}, out) != "");
}

static void testPortalPageEscapes() {
  std::string page = portal::setupPage({{"<b>\"x", -50}}, "");
  CHECK(page.find("<b>\"x") == std::string::npos);
  CHECK(page.find("&lt;b&gt;&quot;x") != std::string::npos);
  CHECK(portal::donePage("A&B").find("A&amp;B") != std::string::npos);
}

// Screen navigation rules (no LVGL needed).
static void testNavigation() {
  CHECK(navTarget(Screen::Radar, Swipe::Left) == Screen::Clock);
  CHECK(navTarget(Screen::Clock, Swipe::Left) == Screen::Weather);
  CHECK(navTarget(Screen::Weather, Swipe::Left) == Screen::Weather);
  CHECK(navTarget(Screen::Weather, Swipe::Right) == Screen::Clock);
  CHECK(navTarget(Screen::Clock, Swipe::Right) == Screen::Radar);
  CHECK(navTarget(Screen::Radar, Swipe::Right) == Screen::Radar);
  CHECK(navTarget(Screen::Radar, Swipe::Up) == Screen::List);
  CHECK(navTarget(Screen::Radar, Swipe::Down) == Screen::Settings);
  CHECK(navTarget(Screen::Clock, Swipe::Up) == Screen::Clock);
  CHECK(navTarget(Screen::Weather, Swipe::Down) == Screen::Weather);
  CHECK(navTarget(Screen::List, Swipe::Down) == Screen::Radar);
  CHECK(navTarget(Screen::List, Swipe::Left) == Screen::List);
  CHECK(navTarget(Screen::Settings, Swipe::Up) == Screen::Radar);
  CHECK(navTarget(Screen::Radar, Swipe::None) == Screen::Radar);
  CHECK(navPageIndex(Screen::Weather) == 2);
  CHECK(navPageIndex(Screen::List) == -1);
  CHECK(navPageScreen(1, Screen::Radar) == Screen::Clock);
  CHECK(navPageScreen(7, Screen::List) == Screen::List);
}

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

static void testGeocoder() {
  CHECK(geocoder::requestPath("1012 AB") ==
        "/bzk/locatieserver/search/v3_1/free?q=postcode:1012AB"
        "&fq=type:postcode&rows=1&fl=centroide_ll");
  CHECK(geocoder::requestPath("0123 AB").empty());
  CHECK(geocoder::requestPath("1234").empty());
  CHECK(geocoder::requestPath("1234 A1").empty());
  float lat = 0, lon = 0;
  const char* ok =
      "{\"response\":{\"numFound\":1,\"docs\":[{\"centroide_ll\":"
      "\"POINT(4.89707 52.37403)\"}]}}";
  CHECK(geocoder::parseResponse(ok, lat, lon) == geocoder::Result::Ok);
  CHECK(lat > 52.37f && lat < 52.38f);
  CHECK(lon > 4.89f && lon < 4.90f);
  CHECK(geocoder::parseResponse("{\"response\":{\"numFound\":0,\"docs\":[]}}",
                                lat, lon) == geocoder::Result::NotFound);
  CHECK(geocoder::parseResponse("<html>", lat, lon) == geocoder::Result::BadResponse);
  CHECK(geocoder::parseResponse("{\"centroide_ll\":\"POINT(x y)\"}", lat, lon) ==
        geocoder::Result::BadResponse);
  CHECK(geocoder::parseResponse("{\"centroide_ll\":\"POINT(10 20)\"}", lat, lon) ==
        geocoder::Result::BadResponse);
}

static void testRadarRings() {
  puts("radar ring distances and labels follow the range");
  CHECK(radarRingKm(40, 0) == 10);
  CHECK(radarRingKm(40, 3) == 40);
  CHECK(radarRingKm(20, 1) == 10);
  CHECK(radarRingKm(80, 2) == 60);
  char text[12];
  const char* want40[] = {"", "20", "30", "40 km"};
  const char* want20[] = {"", "10", "15", "20 km"};
  const char* want80[] = {"", "40", "60", "80 km"};
  for (int i = 0; i < kRadarRingCount; i++) {
    radarRingLabel(40, i, text, sizeof(text));
    CHECK(strcmp(text, want40[i]) == 0);
    radarRingLabel(20, i, text, sizeof(text));
    CHECK(strcmp(text, want20[i]) == 0);
    radarRingLabel(80, i, text, sizeof(text));
    CHECK(strcmp(text, want80[i]) == 0);
  }
  radarRingLabel(40, 4, text, sizeof(text));
  CHECK(text[0] == '\0');
}

static void testRadarRingLabelLayout() {
  puts("radar ring labels: positions, visibility per mode and callsign obstacles");
  CHECK(radarRingLabelTopY(90) == 154);   // "20"
  CHECK(radarRingLabelTopY(135) == 109);  // "30"
  CHECK(radarRingLabelTopY(180) == 64);   // "40 km"

  for (RadarLabelMode m : {RadarLabelMode::Day, RadarLabelMode::Night, RadarLabelMode::LocationEstimated}) {
    CHECK(!radarRingLabelVisible(0, m));  // 10 km ring never has a label
    CHECK(!radarRingLabelVisible(4, m));
    CHECK(radarRingLabelVisible(1, m));   // "20" is always shown
  }
  CHECK(radarRingLabelVisible(2, RadarLabelMode::Day));
  CHECK(radarRingLabelVisible(3, RadarLabelMode::Day));
  CHECK(!radarRingLabelVisible(2, RadarLabelMode::Night));
  CHECK(radarRingLabelVisible(3, RadarLabelMode::Night));
  CHECK(radarRingLabelVisible(2, RadarLabelMode::LocationEstimated));
  CHECK(!radarRingLabelVisible(3, RadarLabelMode::LocationEstimated));

  // "20" box: about 27 x 20 px centered on x = 240, top at y = 154.
  const RadarRect labels[] = {{227, 154, 253, 173}};
  CHECK(radarCallsignBlocked({200, 160, 260, 178}, labels, 1));   // Over the label
  CHECK(radarCallsignBlocked({253, 173, 300, 190}, labels, 1));   // Touches a corner
  CHECK(!radarCallsignBlocked({254, 160, 320, 178}, labels, 1));  // Just right of it
  CHECK(!radarCallsignBlocked({200, 174, 260, 192}, labels, 1));  // Just below it
  CHECK(!radarCallsignBlocked({200, 160, 260, 178}, labels, 0));  // No labels
}

int main() {
  testGeocoder();
  testConnectsToStrongestKnown();
  testWaitsForScan();
  testBackoffDoublesToMax();
  testReconnectsAfterRouterCycle();
  testConnectTimeout();
  testRoamsToStrongerAfterRescan();
  testFallbackToSecrets();
  testConfiguredNetworksBeatFallback();
  testStatusBeforeBeginAndRssi();
  testPortalApName();
  testPortalQrPayload();
  testPortalCleanScan();
  testPortalPostcode();
  testPortalValidate();
  testPortalPageEscapes();
  testNavigation();
  testTimeCore();
  testClockLogic();
  testRadarRings();
  testRadarRingLabelLayout();
  if (failures) {
    printf("%d check(s) failed\n", failures);
    return 1;
  }
  puts("all tests passed");
  return 0;
}
