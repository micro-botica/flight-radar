// Host-side tests for WifiManager using a fake driver and clock.
#include <stdio.h>
#include <string.h>

#include <math.h>

#include <string>

#include "../src/data/aircraft_fetch_core.h"
#include "../src/data/aircraft_motion.h"
#include "../src/data/aircraft_parser.h"
#include "../src/data/fake_aircraft_source.h"
#include "../src/data/geocoder_core.h"
#include "../src/data/time_core.h"
#include "../src/data/weather_core.h"
#include "../src/data/wifi_manager.h"
#include "../src/setup/portal_core.h"
#include "../src/setup/portal_pages.h"
#include "../src/ui/altitude_band.h"
#include "../src/ui/clock_logic.h"
#include "../src/ui/navigation_logic.h"
#include "../src/ui/radar_logic.h"
#include "../src/ui/sweep_logic.h"
#include "../src/ui/weather_logic.h"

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

// Weather: Open-Meteo request, parsing, schedule and display helpers.
static void testWeather() {
  using namespace weathercore;
  const std::string path = requestPath(52.37f, 4.9f);
  CHECK(path.find("latitude=52.3700&longitude=4.9000") != std::string::npos);
  CHECK(path.find("forecast_hours=5") != std::string::npos);
  CHECK(path.find("timezone=Europe%2FAmsterdam") != std::string::npos);
  CHECK(path.find("wind_speed_unit=ms") != std::string::npos);

  // Real answer for Amsterdam, 7 December 2026.
  const char* ok =
      "{\"latitude\":52.366,\"longitude\":4.901,\"generationtime_ms\":0.18,"
      "\"utc_offset_seconds\":3600,\"timezone\":\"Europe/Amsterdam\","
      "\"timezone_abbreviation\":\"GMT+1\",\"elevation\":11.0,"
      "\"current_units\":{\"time\":\"iso8601\",\"interval\":\"seconds\","
      "\"temperature_2m\":\"\xC2\xB0" "C\",\"weather_code\":\"wmo code\","
      "\"wind_speed_10m\":\"m/s\",\"wind_direction_10m\":\"\xC2\xB0\",\"is_day\":\"\"},"
      "\"current\":{\"time\":\"2026-12-07T21:30\",\"interval\":900,"
      "\"temperature_2m\":6.5,\"weather_code\":3,\"wind_speed_10m\":3.00,"
      "\"wind_direction_10m\":220,\"is_day\":0},"
      "\"hourly_units\":{\"time\":\"iso8601\",\"temperature_2m\":\"\xC2\xB0" "C\","
      "\"weather_code\":\"wmo code\",\"precipitation_probability\":\"%\"},"
      "\"hourly\":{\"time\":[\"2026-12-07T21:00\",\"2026-12-07T22:00\","
      "\"2026-12-07T23:00\",\"2026-12-08T00:00\",\"2026-12-08T01:00\"],"
      "\"temperature_2m\":[6.4,6.5,6.2,6.2,6.3],\"weather_code\":[3,3,3,3,51],"
      "\"precipitation_probability\":[2,2,2,3,6]}}";
  Weather w;
  CHECK(parseResponse(ok, w) == Result::Ok);
  CHECK(w.valid);
  CHECK(w.updatedHour == 21 && w.updatedMinute == 30);
  CHECK(w.temperatureC > 6.4f && w.temperatureC < 6.6f);
  CHECK(w.weatherCode == 3);
  CHECK(w.windSpeedMs > 2.9f && w.windSpeedMs < 3.1f);
  CHECK(w.windDirectionDeg == 220);
  CHECK(!w.isDay);
  CHECK(w.precipitationChance == 2);
  CHECK(w.hours[0].hour == 22 && w.hours[1].hour == 23);
  CHECK(w.hours[2].hour == 0 && w.hours[3].hour == 1);
  CHECK(w.hours[3].weatherCode == 51 && w.hours[3].precipitationChance == 6);
  CHECK(w.hours[1].temperatureC > 6.1f && w.hours[1].temperatureC < 6.3f);

  // Unknown rain chance (null) is allowed, a missing forecast hour is not.
  std::string nulls = ok;
  nulls.replace(nulls.find("[2,2,2,3,6]"), 11, "[null,2,null,3,6]");
  Weather n;
  CHECK(parseResponse(nulls, n) == Result::Ok);
  CHECK(n.precipitationChance == -1 && n.hours[1].precipitationChance == -1);
  CHECK(n.hours[0].precipitationChance == 2);
  std::string shortList = ok;
  shortList.replace(shortList.find("[6.4,6.5,6.2,6.2,6.3]"), 21, "[6.4,6.5]");
  CHECK(parseResponse(shortList, n) == Result::BadResponse);

  // A bad answer leaves the last good weather untouched.
  CHECK(parseResponse("<html>error</html>", w) == Result::BadResponse);
  CHECK(parseResponse("{\"error\":true,\"reason\":\"x\"}", w) == Result::BadResponse);
  CHECK(w.valid && w.weatherCode == 3);

  CHECK(weather::beaufort(0.0f) == 0);
  CHECK(weather::beaufort(3.0f) == 2);
  CHECK(weather::beaufort(5.5f) == 4);
  CHECK(weather::beaufort(20.0f) == 8);
  CHECK(weather::beaufort(40.0f) == 12);
  CHECK(strcmp(weather::windDirectionText(0), "N") == 0);
  CHECK(strcmp(weather::windDirectionText(220), "ZW") == 0);
  CHECK(strcmp(weather::windDirectionText(337), "NW") == 0);
  CHECK(strcmp(weather::windDirectionText(338), "N") == 0);
  CHECK(strcmp(weather::windDirectionText(90), "O") == 0);
  CHECK(weather::iconFor(0) == WeatherIcon::Sun);
  CHECK(weather::iconFor(2) == WeatherIcon::PartlyCloudy);
  CHECK(weather::iconFor(45) == WeatherIcon::Cloudy);
  CHECK(weather::iconFor(61) == WeatherIcon::Rain);
  CHECK(weather::iconFor(95) == WeatherIcon::Rain);
  CHECK(strcmp(weather::description(3), "Bewolkt") == 0);
  CHECK(strcmp(weather::description(81), "Regenbuien") == 0);
  CHECK(strcmp(weather::description(42), "Onbekend") == 0);

  // Schedule: right away, then every 15 min; retries 1, 2, 4 ... 15 min.
  Schedule s;
  CHECK(s.due(1000, 52.0f, 5.0f));
  s.fetched(1000, 52.0f, 5.0f, true);
  CHECK(!s.due(1000 + kIntervalMs - 1, 52.0f, 5.0f));
  CHECK(s.due(1000 + kIntervalMs, 52.0f, 5.0f));
  CHECK(s.due(2000, 52.5f, 5.0f));  // new location: fetch now
  s.fetched(5000, 52.0f, 5.0f, false);
  CHECK(s.waitMs() == 60000);
  s.fetched(5000, 52.0f, 5.0f, false);
  CHECK(s.waitMs() == 120000);
  for (int i = 0; i < 6; i++) s.fetched(5000, 52.0f, 5.0f, false);
  CHECK(s.waitMs() == kIntervalMs);
  s.fetched(5000, 52.0f, 5.0f, true);
  s.fetched(5000, 52.0f, 5.0f, false);
  CHECK(s.waitMs() == 60000);  // retry delay starts over after a success
  Schedule wrap;
  wrap.fetched(0xFFFFF000u, 52.0f, 5.0f, true);
  CHECK(!wrap.due(0x00001000u, 52.0f, 5.0f));  // millis() wrapped, 8 s later
}

static void testWeatherLogic() {
  using namespace weatherlogic;
  char text[32];
  formatTemperature(9.4f, true, text, sizeof(text));
  CHECK(strcmp(text, "9\xC2\xB0") == 0);
  formatTemperature(8.6f, true, text, sizeof(text));
  CHECK(strcmp(text, "9\xC2\xB0") == 0);
  formatTemperature(-2.6f, true, text, sizeof(text));
  CHECK(strcmp(text, "-3\xC2\xB0") == 0);
  formatTemperature(-0.2f, true, text, sizeof(text));
  CHECK(strcmp(text, "0\xC2\xB0") == 0);
  formatTemperature(5.0f, false, text, sizeof(text));
  CHECK(strcmp(text, "--\xC2\xB0") == 0);

  Weather w;
  formatWind(w, text, sizeof(text));
  CHECK(strcmp(text, "--") == 0);
  CHECK(strcmp(description(w), "Weer wordt opgehaald") == 0);
  w.valid = true;
  w.windDirectionDeg = 225;
  w.windSpeedMs = 6.0f;
  w.weatherCode = 2;
  formatWind(w, text, sizeof(text));
  CHECK(strcmp(text, "ZW 4 Bft") == 0);
  CHECK(strcmp(description(w), "Half bewolkt") == 0);

  formatChance(30, text, sizeof(text));
  CHECK(strcmp(text, "30%") == 0);
  formatChance(0, text, sizeof(text));
  CHECK(strcmp(text, "0%") == 0);
  formatChance(-1, text, sizeof(text));
  CHECK(strcmp(text, "--") == 0);
  formatChance(140, text, sizeof(text));
  CHECK(strcmp(text, "100%") == 0);

  formatHour(15, text, sizeof(text));
  CHECK(strcmp(text, "15:00") == 0);
  formatHour(0, text, sizeof(text));
  CHECK(strcmp(text, "0:00") == 0);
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

// Shortened adsb.lol answer around Zaandam (52.4386, 4.8133). The first
// aircraft is real data from the live-data branch; the others cover the
// edge cases: on the ground, no position, missing fields.
static const char kAdsbLol[] = R"({
  "ac": [
    {"hex": "485778", "type": "adsb_icao", "flight": "KLM930  ", "r": "PH-EXR",
     "t": "E75L", "alt_baro": 12650, "alt_geom": 13375, "gs": 338.1,
     "track": 152.9, "true_heading": 158.69, "baro_rate": -1088,
     "geom_rate": -1088, "lat": 52.727646, "lon": 3.797073, "nav_modes":
     ["autopilot", "vnav"], "mlat": [], "seen": 0.0, "dst": 40.867, "dir": 295.5},
    {"hex": "484c5a", "flight": "KLM1038 ", "r": "PH-EXA", "t": "E190",
     "alt_baro": "ground", "true_heading": 89.6, "lat": 52.3086, "lon": 4.7639,
     "ownOp": "KLM Cityhopper"},
    {"hex": "~2a3b4c", "flight": "", "alt_baro": 2300, "gs": 95},
    {"hex": "3c6dd2", "flight": "DLH4AB", "alt_baro": 37000, "gs": 451.2,
     "geom_rate": 64, "track": -0.4, "lat": 52.45, "lon": 4.82}
  ],
  "now": 1765100000000, "total": 4
})";

static void testAircraftParser() {
  puts("parses adsb.lol JSON into a sorted list of Aircraft");
  static AircraftList list;  // static: too big for a comfortable stack frame
  CHECK(aircraftparser::parse(kAdsbLol, sizeof(kAdsbLol) - 1, 52.4386f, 4.8133f, list) ==
        aircraftparser::Result::Ok);
  CHECK(list.count == 4);
  CHECK(list.total == 4);
  if (list.count != 4) return;

  // Nearest first, the aircraft without a position last.
  const Aircraft& near = list.items[0];
  const Aircraft& ground = list.items[1];
  const Aircraft& klm = list.items[2];
  const Aircraft& noPos = list.items[3];
  CHECK(strcmp(near.callsign, "DLH4AB") == 0);
  CHECK(strcmp(ground.callsign, "KLM1038") == 0);
  CHECK(strcmp(klm.callsign, "KLM930") == 0);  // Trailing spaces removed
  CHECK(!noPos.hasPosition);

  // All fields of a complete aircraft.
  CHECK(strcmp(klm.icao, "485778") == 0);
  CHECK(strcmp(klm.registration, "PH-EXR") == 0);
  CHECK(strcmp(klm.type, "E75L") == 0);
  CHECK(klm.airline[0] == '\0');  // No ownOp in the answer
  CHECK(klm.altitudeFt == 12650);
  CHECK(klm.groundSpeedKt == 338);
  CHECK(klm.trackDeg == 153);
  CHECK(klm.verticalRateFpm == -1088);
  CHECK(klm.trend == VerticalTrend::Descending);
  CHECK(klm.hasPosition && !klm.onGround);
  CHECK(fabsf(klm.distanceKm - 40.867f * 1.852f) < 1.0f);  // dst is in nautical miles
  CHECK(klm.bearingDeg >= 294 && klm.bearingDeg <= 297);   // dir is 295.5

  // On the ground: no altitude, nose direction as track, operator name.
  CHECK(ground.onGround);
  CHECK(ground.altitudeFt == 0);
  CHECK(ground.groundSpeedKt == 0);
  CHECK(ground.trackDeg == 90);
  CHECK(strcmp(ground.airline, "KLM Cityhopper") == 0);
  CHECK(strcmp(ground.icao, "484C5A") == 0);  // Upper case

  // No position: '~' dropped from the address, empty callsign.
  CHECK(strcmp(noPos.icao, "2A3B4C") == 0);
  CHECK(noPos.callsign[0] == '\0');
  CHECK(noPos.registration[0] == '\0');
  CHECK(noPos.altitudeFt == 2300);
  CHECK(noPos.distanceKm == 0.0f);

  // geom_rate when baro_rate is missing, small rate counts as level,
  // a track just below 0 wraps to 0.
  CHECK(near.verticalRateFpm == 64);
  CHECK(near.trend == VerticalTrend::Level);
  CHECK(near.trackDeg == 0);
  CHECK(near.distanceKm < 2.0f);
}

static void testAircraftParserSourcesAndErrors() {
  puts("aircraft parser: adsb.fi list name, empty list and errors");
  static AircraftList list;
  const char fi[] =
      R"({"aircraft":[{"hex":"4ca7b3","flight":"RYR72HA ","t":"B38M",)"
      R"("desc":"BOEING 737 MAX 8","alt_baro":37000,"lat":52.5,"lon":4.9}]})";
  CHECK(aircraftparser::parse(fi, sizeof(fi) - 1, 52.4386f, 4.8133f, list) ==
        aircraftparser::Result::Ok);
  CHECK(list.count == 1);
  CHECK(strcmp(list.items[0].callsign, "RYR72HA") == 0);
  CHECK(strcmp(list.items[0].type, "B38M") == 0);

  const char empty[] = R"({"ac":[],"total":0})";
  CHECK(aircraftparser::parse(empty, sizeof(empty) - 1, 52.0f, 4.0f, list) ==
        aircraftparser::Result::Ok);
  CHECK(list.count == 0);

  const char noList[] = R"({"msg":"No error","now":1765100000000})";
  CHECK(aircraftparser::parse(noList, sizeof(noList) - 1, 52.0f, 4.0f, list) ==
        aircraftparser::Result::NoList);
  CHECK(list.count == 0);

  const char broken[] = R"({"ac":[{"hex":"485778",)";
  CHECK(aircraftparser::parse(broken, sizeof(broken) - 1, 52.0f, 4.0f, list) ==
        aircraftparser::Result::BadJson);
  CHECK(list.count == 0);
  CHECK(aircraftparser::parse("", 0, 52.0f, 4.0f, list) == aircraftparser::Result::BadJson);
}

static void testAircraftParserKeepsNearest() {
  puts("aircraft parser keeps the nearest aircraft when the list is full");
  // kMaxAircraft + 6 aircraft, each 0.01 degree further north than the last,
  // in reverse order so the nearest come last in the answer.
  std::string json = "{\"ac\":[";
  const int n = static_cast<int>(kMaxAircraft) + 6;
  for (int i = n - 1; i >= 0; i--) {
    char item[96];
    snprintf(item, sizeof(item), "{\"hex\":\"%06x\",\"lat\":%.4f,\"lon\":4.0}%s", i,
             52.0 + 0.01 * (i + 1), i > 0 ? "," : "");
    json += item;
  }
  json += "]}";
  static AircraftList list;
  CHECK(aircraftparser::parse(json.c_str(), json.size(), 52.0f, 4.0f, list) ==
        aircraftparser::Result::Ok);
  CHECK(list.total == static_cast<size_t>(n));
  CHECK(list.count == kMaxAircraft);
  CHECK(strcmp(list.items[0].icao, "000000") == 0);
  bool sorted = true;
  for (size_t i = 1; i < list.count; i++) {
    if (list.items[i].distanceKm < list.items[i - 1].distanceKm) sorted = false;
  }
  CHECK(sorted);
  // The farthest kept one is number kMaxAircraft - 1; the 6 beyond it are dropped.
  char want[8];
  snprintf(want, sizeof(want), "%06X", static_cast<unsigned>(kMaxAircraft - 1));
  CHECK(strcmp(list.items[kMaxAircraft - 1].icao, want) == 0);
}

static void testRadarProjection() {
  puts("radar projection: distance and bearing to a point on the screen");
  // North is up, east is right. At 40 km the outer ring (180 px) is 40 km.
  RadarPoint p = radarProject(40.0f, 0.0f, 40);
  CHECK(p.visible && p.x == 240 && p.y == 60);
  p = radarProject(20.0f, 90.0f, 40);
  CHECK(p.visible && p.x == 330 && p.y == 240);
  p = radarProject(10.0f, 180.0f, 40);
  CHECK(p.visible && p.x == 240 && p.y == 285);
  p = radarProject(30.0f, 270.0f, 40);
  CHECK(p.visible && p.x == 105 && p.y == 240);
  p = radarProject(40.0f, 45.0f, 40);  // 180 px at 45 degrees: 127.3 px each way
  CHECK(p.visible && p.x == 367 && p.y == 113);
  p = radarProject(0.0f, 123.0f, 40);  // Right above home
  CHECK(p.visible && p.x == 240 && p.y == 240);

  // The scale follows the range: 40 km is the outer ring at 40 km, the
  // second ring at 80 km, and outside the radar at 20 km.
  p = radarProject(40.0f, 0.0f, 80);
  CHECK(p.visible && p.x == 240 && p.y == 150);
  p = radarProject(10.0f, 0.0f, 20);
  CHECK(p.visible && p.x == 240 && p.y == 150);
  CHECK(!radarProject(40.0f, 0.0f, 20).visible);

  // Outside the range or invalid: not drawn.
  CHECK(!radarProject(40.1f, 0.0f, 40).visible);
  CHECK(!radarProject(-1.0f, 0.0f, 40).visible);
  CHECK(!radarProject(NAN, 0.0f, 40).visible);
  CHECK(!radarProject(5.0f, 0.0f, 0).visible);

  // From an aircraft, after aircraftDerive(). Home is Zaandam (52.4386, 4.8133).
  Aircraft a = {};
  a.hasPosition = true;
  a.lat = 52.6186f;  // 0.18 degree north: about 20 km
  a.lon = 4.8133f;
  aircraftDerive(a, 52.4386f, 4.8133f);
  p = radarProject(a, 40);
  CHECK(p.visible && p.x == 240 && p.y >= 148 && p.y <= 152);
  CHECK(!radarProject(a, 10).visible);  // 20 km is outside a 10 km range
  a.hasPosition = false;
  CHECK(!radarProject(a, 40).visible);
}

static void testAltitudeBand() {
  puts("altitude bands of the aircraft colors");
  CHECK(altitudeBandMeters(0) == 0);
  CHECK(altitudeBandMeters(999) == 0);
  CHECK(altitudeBandMeters(1000) == 1);
  CHECK(altitudeBandMeters(2999) == 1);
  CHECK(altitudeBandMeters(3000) == 2);
  CHECK(altitudeBandMeters(6000) == 3);
  CHECK(altitudeBandMeters(8999) == 3);
  CHECK(altitudeBandMeters(9000) == 4);
  CHECK(altitudeBandMeters(-200) == 0);  // Below sea level near Schiphol
  Aircraft a = {};
  a.altitudeFt = 3280;  // 999.7 m: rounds to 1000 m
  CHECK(aircraftAltitudeMeters(a) == 1000);
  CHECK(aircraftAltitudeBand(a) == 1);
  a.altitudeFt = 2500;  // 762 m
  CHECK(aircraftAltitudeBand(a) == 0);
  a.altitudeFt = 14000;  // 4267 m
  CHECK(aircraftAltitudeBand(a) == 2);
  a.altitudeFt = 25000;  // 7620 m
  CHECK(aircraftAltitudeBand(a) == 3);
  a.altitudeFt = 36000;  // 10973 m
  CHECK(aircraftAltitudeBand(a) == 4);
  a.onGround = true;  // On the ground counts as low, whatever the altitude says
  CHECK(aircraftAltitudeMeters(a) == 0);
  CHECK(aircraftAltitudeBand(a) == 0);
}

static Aircraft radarTestAircraft(const char* callsign, float distanceKm, int bearingDeg) {
  Aircraft a = {};
  snprintf(a.callsign, sizeof(a.callsign), "%s", callsign);
  a.hasPosition = true;
  a.distanceKm = distanceKm;
  a.bearingDeg = static_cast<int16_t>(bearingDeg);
  return a;
}

static void testRadarPlaceAircraft() {
  puts("radar: icons, callsign sides, label limit and overlap");
  // Callsign side: right of the icon, or left from x = 320.
  RadarRect r = radarCallsignRect(200, 100, 60, 22);
  CHECK(r.x1 == 216 && r.x2 == 275 && r.y1 == 89 && r.y2 == 110);
  r = radarCallsignRect(320, 100, 60, 22);
  CHECK(r.x2 == 304 && r.x1 == 245);
  r = radarCallsignRect(319, 100, 60, 22);
  CHECK(r.x1 == 335);
  r = radarCallsignRectSide(200, 100, 60, 22, true);
  CHECK(r.x2 == 184 && r.x1 == 125);
  CHECK(radarRectOnScreen({200, 200, 280, 280}));
  CHECK(!radarRectOnScreen({380, 60, 400, 80}));  // Corner past the 230 px circle

  // Six aircraft, nearest first. One without position, one out of range,
  // one without a callsign.
  Aircraft list[7] = {
      radarTestAircraft("AAA1", 10.0f, 180),  // (240, 285), label right
      radarTestAircraft("BBB2", 20.0f, 90),   // (330, 240), label left
      radarTestAircraft("", 22.0f, 135),      // No callsign: never labeled
      radarTestAircraft("CCC3", 25.0f, 270),  // (127, 240)
      radarTestAircraft("DDD4", 30.0f, 225),
      radarTestAircraft("EEE5", 35.0f, 315),  // 5th labeled candidate: over the limit
      radarTestAircraft("FFF6", 50.0f, 0),    // Outside 40 km
  };
  int widths[7] = {50, 50, 0, 50, 50, 50, 50};
  RadarBlip blips[8];
  int n = radarPlaceAircraft(list, 7, 40, kRadarMaxLabels, false, widths, 22, nullptr, 0,
                             nullptr, blips, 8);
  CHECK(n == 6);  // FFF6 is out of range
  CHECK(blips[0].index == 0 && blips[0].x == 240 && blips[0].y == 285);
  CHECK(blips[0].labeled && blips[0].iconSize == kRadarIconSizeLabeled);
  CHECK(blips[0].label.x1 == 256 && !blips[0].labelLeft);  // Right of the icon
  CHECK(blips[1].labeled && blips[1].labelLeft && blips[1].label.x2 == 330 - 16);
  CHECK(!blips[2].labeled && blips[2].iconSize == kRadarIconSize);
  CHECK(blips[3].labeled && blips[4].labeled);
  CHECK(!blips[5].labeled && blips[5].iconSize == kRadarIconSize);  // Only 4 labels
  int labels = 0;
  for (int i = 0; i < n; i++) labels += blips[i].labeled ? 1 : 0;
  CHECK(labels == 4);

  // Night: 3 labels and small icons.
  n = radarPlaceAircraft(list, 7, 40, kRadarMaxLabelsNight, true, widths, 22, nullptr, 0,
                         nullptr, blips, 8);
  labels = 0;
  for (int i = 0; i < n; i++) {
    labels += blips[i].labeled ? 1 : 0;
    CHECK(blips[i].iconSize == kRadarIconSize);
  }
  CHECK(labels == 3);

  // The scale follows the range: at 80 km FFF6 (50 km) is visible too.
  n = radarPlaceAircraft(list, 7, 80, kRadarMaxLabels, false, widths, 22, nullptr, 0,
                         nullptr, blips, 8);
  CHECK(n == 7);

  // Taken on its own side: the callsign moves to the other side.
  const RadarRect rightOfAaa = {250, 280, 300, 300};
  n = radarPlaceAircraft(list, 7, 40, kRadarMaxLabels, false, widths, 22, &rightOfAaa, 1,
                         nullptr, blips, 8);
  CHECK(blips[0].labeled && blips[0].labelLeft && blips[0].label.x2 == 240 - 16);

  // Taken on both sides: the place goes to the next aircraft. With 1 label
  // the second aircraft gets it; with 4 the four after the blocked one.
  const RadarRect bothSides = {150, 270, 330, 300};
  n = radarPlaceAircraft(list, 7, 40, 1, false, widths, 22, &bothSides, 1, nullptr, blips, 8);
  CHECK(!blips[0].labeled && blips[0].iconSize == kRadarIconSize);
  CHECK(blips[1].labeled);
  n = radarPlaceAircraft(list, 7, 40, kRadarMaxLabels, false, widths, 22, &bothSides, 1,
                         nullptr, blips, 8);
  labels = 0;
  for (int i = 0; i < n; i++) labels += blips[i].labeled ? 1 : 0;
  CHECK(labels == 4);
  CHECK(!blips[0].labeled && blips[5].labeled);  // EEE5 now gets a callsign

  // Two aircraft close together: the nearer one keeps its own side. The
  // callsign of the second would cover the first icon on the right, so it
  // goes to the left.
  Aircraft close[2] = {
      radarTestAircraft("NEAR", 10.0f, 270),  // (195, 240), label 211..270
      radarTestAircraft("FAR", 12.5f, 270),   // (184, 240): right label 200.. over NEAR
  };
  int closeWidths[2] = {60, 60};
  n = radarPlaceAircraft(close, 2, 40, kRadarMaxLabels, false, closeWidths, 22, nullptr, 0,
                         nullptr, blips, 2);
  CHECK(n == 2);
  CHECK(blips[0].labeled && !blips[0].labelLeft);
  CHECK(blips[1].labeled && blips[1].labelLeft && blips[1].label.x2 == 184 - 16);

  // The home point as an obstacle: just west of home the callsign would
  // cover it on the right, so it goes to the left.
  Aircraft west[1] = {radarTestAircraft("WEST", 4.0f, 270)};  // (222, 240)
  int westWidth[1] = {50};
  const RadarRect home = radarIconRect(240, 240, 20);
  n = radarPlaceAircraft(west, 1, 40, kRadarMaxLabels, false, westWidth, 22, &home, 1, nullptr,
                         blips, 1);
  CHECK(n == 1 && blips[0].labeled && blips[0].labelLeft);

  // Near the round edge: on the right the callsign would leave the screen.
  Aircraft edge[1] = {radarTestAircraft("EDGE", 40.0f, 25)};  // (316, 77)
  int edgeWidth[1] = {60};
  n = radarPlaceAircraft(edge, 1, 40, kRadarMaxLabels, false, edgeWidth, 22, nullptr, 0,
                         nullptr, blips, 1);
  CHECK(n == 1 && blips[0].labeled && blips[0].labelLeft);

  // Sticky callsigns: an aircraft that had its callsign on the left keeps it
  // there, even though right is its own side and free.
  signed char hints[7] = {kRadarHintLeft, kRadarNoHint, kRadarNoHint, kRadarNoHint,
                          kRadarNoHint,   kRadarNoHint, kRadarNoHint};
  n = radarPlaceAircraft(list, 7, 40, kRadarMaxLabels, false, widths, 22, nullptr, 0, hints,
                         blips, 8);
  CHECK(blips[0].labeled && blips[0].labelLeft);
  // And a farther aircraft that had the only callsign keeps it, instead of
  // it jumping to a nearer one.
  signed char hintsFar[7] = {kRadarNoHint, kRadarNoHint, kRadarNoHint, kRadarNoHint,
                             kRadarHintRight, kRadarNoHint, kRadarNoHint};
  n = radarPlaceAircraft(list, 7, 40, 1, false, widths, 22, nullptr, 0, hintsFar, blips, 8);
  CHECK(!blips[0].labeled && blips[4].labeled && !blips[4].labelLeft);
  // A sticky callsign that is taken on both sides gives its place away.
  n = radarPlaceAircraft(list, 7, 40, 1, false, widths, 22, &bothSides, 1, hints, blips, 8);
  CHECK(!blips[0].labeled && blips[1].labeled);

  // Aircraft on the ground are not shown and do not take a callsign.
  Aircraft withGround[3] = {
      radarTestAircraft("GND1", 5.0f, 180),
      radarTestAircraft("FLY1", 10.0f, 90),
      radarTestAircraft("FLY2", 20.0f, 0),
  };
  withGround[0].onGround = true;
  int groundWidths[3] = {40, 40, 40};
  n = radarPlaceAircraft(withGround, 3, 40, 1, false, groundWidths, 22, nullptr, 0, nullptr,
                         blips, 8);
  CHECK(n == 2);
  CHECK(blips[0].index == 1 && blips[0].labeled);  // The label goes to FLY1
  CHECK(!radarShowsAircraft(withGround[0], 40));
  CHECK(radarShowsAircraft(withGround[1], 40));
  CHECK(!radarShowsAircraft(withGround[2], 10));  // Outside the range

  // maxOut limits the output.
  CHECK(radarPlaceAircraft(list, 7, 40, kRadarMaxLabels, false, widths, 22, nullptr, 0,
                           nullptr, blips, 2) == 2);
}

static void testAircraftFetch() {
  puts("aircraft fetch: request path, radius and schedule");
  using namespace aircraftfetch;
  // Radius in nautical miles, rounded up so the whole radar is covered.
  CHECK(radiusNm(20) == 11);
  CHECK(radiusNm(40) == 22);
  CHECK(radiusNm(80) == 44);
  CHECK(radiusNm(0) == 1);
  CHECK(radiusNm(1000) == 250);
  CHECK(requestPath(52.4386f, 4.8133f, 40) == "/v2/point/52.4386/4.8133/22");
  CHECK(requestPath(-33.9f, 151.2f, 20) == "/v2/point/-33.9000/151.2000/11");

  Schedule s;
  CHECK(s.due(0, 52.4f, 4.8f, 40));  // First fetch right away
  s.fetched(1000, 52.4f, 4.8f, 40, true);
  CHECK(!s.due(1000 + kIntervalMs - 1, 52.4f, 4.8f, 40));
  CHECK(s.due(1000 + kIntervalMs, 52.4f, 4.8f, 40));
  CHECK(s.due(2000, 52.4f, 4.8f, 80));     // New range: at once
  CHECK(s.due(2000, 52.5f, 4.8f, 40));     // New place: at once
  CHECK(!s.due(2000, 52.405f, 4.8f, 40));  // Same postcode, rounding
  s.fetched(5000, 52.4f, 4.8f, 40, false);
  CHECK(s.waitMs() == kRetryMs);
  CHECK(!s.due(5000 + kIntervalMs, 52.4f, 4.8f, 40));
  CHECK(s.due(5000 + kRetryMs, 52.4f, 4.8f, 40));
  // millis() wraps after 49 days: the difference still works.
  s.fetched(0xFFFFF000u, 52.4f, 4.8f, 40, true);
  CHECK(!s.due(0x00000100u, 52.4f, 4.8f, 40));
  CHECK(s.due(0xFFFFF000u + kIntervalMs, 52.4f, 4.8f, 40));
}

static void testFakeAircraftSource() {
  puts("fake aircraft source plays back the recording");
  // Every frame of the recording parses into a non-empty list.
  static AircraftList list;
  for (int i = 0; i < recording::kFrameCount; i++) {
    const char* json = recording::kFrames[i];
    CHECK(aircraftparser::parse(json, strlen(json), recording::kLat, recording::kLon, list) ==
          aircraftparser::Result::Ok);
    CHECK(list.count > 0);
  }

  FakeAircraftSource fake;
  static AircraftList first;
  CHECK(fake.update(1000, FakeAircraftSource::kLat, FakeAircraftSource::kLon, first));
  CHECK(fake.frame() == 0);
  CHECK(first.count > 0);
  // Recorded aircraft fall inside the radar around the recording center.
  int inRange = 0;
  for (size_t i = 0; i < first.count; i++) {
    if (first.items[i].hasPosition && first.items[i].distanceKm <= 80.0f) inRange++;
  }
  CHECK(inRange > 0);

  CHECK(!fake.update(1000 + recording::kIntervalMs - 1, recording::kLat, recording::kLon, list));
  CHECK(fake.update(1000 + recording::kIntervalMs, recording::kLat, recording::kLon, list));
  CHECK(fake.frame() == 1);

  // The aircraft move between frames: at least one aircraft of frame 0 is
  // found in frame 1 at a different place (parked ones stay put).
  bool moved = false;
  for (size_t i = 0; i < list.count && !moved; i++) {
    for (size_t j = 0; j < first.count; j++) {
      if (strcmp(list.items[i].icao, first.items[j].icao) == 0 &&
          (list.items[i].lat != first.items[j].lat || list.items[i].lon != first.items[j].lon)) {
        moved = true;
      }
    }
  }
  CHECK(moved);

  // After the last frame it starts again at the first.
  uint32_t now = 1000 + recording::kIntervalMs;
  for (int i = 2; i <= recording::kFrameCount; i++) {
    now += recording::kIntervalMs;
    CHECK(fake.update(now, recording::kLat, recording::kLon, list));
  }
  CHECK(fake.frame() == 0);
}

static void testAircraftMotion() {
  puts("aircraft move along their track between updates");
  // 360 kt is 666.72 km/h: 11.1 km per minute.
  Aircraft a = {};
  a.hasPosition = true;
  a.lat = 52.0f;
  a.lon = 4.0f;
  a.groundSpeedKt = 360;
  a.trackDeg = 0;  // North
  aircraftAdvance(a, 60.0f);
  aircraftDerive(a, 52.0f, 4.0f);
  CHECK(fabsf(a.distanceKm - 11.11f) < 0.1f);
  CHECK(a.bearingDeg == 0 || a.bearingDeg == 359);
  CHECK(a.lon == 4.0f);

  a.lat = 52.0f;
  a.lon = 4.0f;
  a.trackDeg = 90;  // East: same distance, bearing 90
  aircraftAdvance(a, 60.0f);
  aircraftDerive(a, 52.0f, 4.0f);
  CHECK(fabsf(a.distanceKm - 11.11f) < 0.1f);
  CHECK(a.bearingDeg >= 89 && a.bearingDeg <= 90);

  a.lat = 52.0f;
  a.lon = 4.0f;
  a.trackDeg = 225;  // South-west
  aircraftAdvance(a, 30.0f);
  aircraftDerive(a, 52.0f, 4.0f);
  CHECK(fabsf(a.distanceKm - 5.56f) < 0.1f);
  CHECK(a.bearingDeg >= 224 && a.bearingDeg <= 226);

  // Standing still, no position or no time: nothing moves.
  Aircraft still = a;
  still.groundSpeedKt = 0;
  aircraftAdvance(still, 60.0f);
  CHECK(still.lat == a.lat && still.lon == a.lon);
  Aircraft noPos = a;
  noPos.hasPosition = false;
  aircraftAdvance(noPos, 60.0f);
  CHECK(noPos.lat == a.lat);
  Aircraft noTime = a;
  aircraftAdvance(noTime, 0.0f);
  CHECK(noTime.lat == a.lat);

  // Sorting: nearest first, no position last.
  Aircraft list[4] = {};
  list[0].hasPosition = true;
  list[0].distanceKm = 30.0f;
  list[1].hasPosition = false;
  list[2].hasPosition = true;
  list[2].distanceKm = 5.0f;
  list[3].hasPosition = true;
  list[3].distanceKm = 12.0f;
  aircraftSortByDistance(list, 4);
  CHECK(list[0].distanceKm == 5.0f && list[1].distanceKm == 12.0f);
  CHECK(list[2].distanceKm == 30.0f && !list[3].hasPosition);
}

static void testRadarSweep() {
  puts("radar sweep turns at the right speed and redraws only its slice");
  // 6 s per revolution in the day, 14 s at night; trail only in the day.
  CHECK(sweepPeriodMs(false) == 6000 && sweepPeriodMs(true) == 14000);
  CHECK(sweepTrailDeg(false) == 30 && sweepTrailDeg(true) == 0);
  CHECK(sweepAngleDeg(0, 6000) == 0);
  CHECK(sweepAngleDeg(1500, 6000) == 90);   // A quarter turn: east
  CHECK(sweepAngleDeg(3000, 6000) == 180);
  CHECK(sweepAngleDeg(5999, 6000) == 359);
  CHECK(sweepAngleDeg(6000, 6000) == 0);    // Next revolution
  CHECK(sweepAngleDeg(7000, 14000) == 180);
  CHECK(sweepAngleDeg(100, 0) == 0);        // No period: stands still
  // The clock wrapping around does not break it.
  CHECK(sweepAngleDeg(0xFFFFFFFFu, 6000) >= 0 && sweepAngleDeg(0xFFFFFFFFu, 6000) < 360);

  CHECK(sweepWrapDeg(-30) == 330 && sweepWrapDeg(390) == 30 && sweepWrapDeg(-720) == 0);
  // LVGL counts from east: north is 270, east 0.
  CHECK(sweepLvglAngle(0) == 270 && sweepLvglAngle(90) == 0 && sweepLvglAngle(180) == 90);
  CHECK(sweepOpa(7) == 18 && sweepOpa(12) == 31 && sweepOpa(100) == 255 && sweepOpa(0) == 0);

  const SweepPoint n = sweepPoint(240, 240, 180, 0);
  const SweepPoint e = sweepPoint(240, 240, 180, 90);
  CHECK(n.x == 240 && n.y == 60);
  CHECK(e.x == 420 && e.y == 240);

  // A line pointing north: from the center straight up.
  RadarRect r = sweepSliceBounds(240, 240, 180, 0, 0, 0);
  CHECK(r.x1 == 240 && r.x2 == 240 && r.y1 == 60 && r.y2 == 240);
  // The north-east quarter, padded by 3.
  r = sweepSliceBounds(240, 240, 180, 0, 90, 3);
  CHECK(r.x1 == 237 && r.y1 == 57 && r.x2 == 423 && r.y2 == 243);
  // A slice across north reaches the top of the circle.
  r = sweepSliceBounds(240, 240, 180, 350, 20, 0);
  CHECK(r.y1 == 60 && r.x1 < 240 && r.x2 > 240 && r.y2 == 240);
  // A slice across west reaches the left edge, but not the top.
  r = sweepSliceBounds(240, 240, 180, 260, 20, 0);
  CHECK(r.x1 == 60 && r.y1 > 60 && r.x2 == 240);
  // A full turn is the whole disc.
  r = sweepSliceBounds(240, 240, 180, 123, 360, 2);
  CHECK(r.x1 == 58 && r.y1 == 58 && r.x2 == 422 && r.y2 == 422);

  // Moving from 40 to 43 degrees in the day redraws 10 to 43 degrees: the old
  // fan (10 to 40) and the new one (13 to 43). Both lie in the north-east.
  r = sweepDirtyArea(240, 240, 180, 40, 43, 30, 0);
  const RadarRect expected = sweepSliceBounds(240, 240, 180, 10, 33, 0);
  CHECK(r.x1 == expected.x1 && r.y1 == expected.y1 && r.x2 == expected.x2 &&
        r.y2 == expected.y2);
  CHECK(r.x1 == 240 && r.y2 == 240 && r.x2 < 420 && r.y1 > 60);
  // Small enough: far less than the whole radar (360 x 360).
  CHECK((r.x2 - r.x1 + 1) * (r.y2 - r.y1 + 1) < 360 * 360 / 4);
  // Crossing north (358 to 2) wraps around.
  r = sweepDirtyArea(240, 240, 180, 358, 2, 30, 0);
  CHECK(r.y1 == 60 && r.x1 < 240 && r.x2 > 240);
  // At night only the line: from 90 to 92 is a thin strip to the east.
  r = sweepDirtyArea(240, 240, 180, 90, 92, 0, 0);
  CHECK(r.x1 == 240 && r.x2 == 420 && r.y1 == 240 && r.y2 - r.y1 < 10);
  // A big jump (screen stalled) redraws the whole disc.
  r = sweepDirtyArea(240, 240, 180, 0, 340, 30, 0);
  CHECK(r.x1 == 60 && r.y1 == 60 && r.x2 == 420 && r.y2 == 420);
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
  testWeather();
  testWeatherLogic();
  testRadarRings();
  testRadarRingLabelLayout();
  testRadarProjection();
  testAltitudeBand();
  testRadarPlaceAircraft();
  testRadarSweep();
  testAircraftParser();
  testAircraftParserSourcesAndErrors();
  testAircraftParserKeepsNearest();
  testAircraftFetch();
  testFakeAircraftSource();
  testAircraftMotion();
  if (failures) {
    printf("%d check(s) failed\n", failures);
    return 1;
  }
  puts("all tests passed");
  return 0;
}
