#include <Arduino.h>
#include <lvgl.h>
#include <time.h>

#if __has_include("secrets.h")
#include "secrets.h"
#endif

#include "data/aircraft_client.h"
#include "data/aircraft_fetch_core.h"
#include "data/arduino_wifi_driver.h"
#include "data/fake_aircraft_source.h"
#include "data/geocoder.h"
#include "data/profile_store.h"
#include "data/profile_web.h"
#include "data/settings_store.h"
#include "data/time_sync.h"
#include "data/weather_client.h"
#include "data/wifi_manager.h"
#include "fw_version.h"
#include "setup/setup_portal.h"
#include "ui/clock_screen.h"
#include "ui/display.h"
#include "ui/list_screen.h"
#include "ui/navigation.h"
#include "ui/radar_screen.h"
#include "ui/settings_screen.h"
#include "ui/status_screen.h"
#include "ui/weather_screen.h"

static ArduinoWifiDriver wifiDriver;
static ArduinoWifiClock wifiClock;
static WifiManager wifi(wifiDriver, wifiClock);
static ProfileStore profiles;
static ProfileWeb profileWeb(profiles);
static TimeSync timeSync;
static WeatherClient weatherClient;
static AircraftClient aircraftClient;
static AircraftList aircraftList;  // Newest list, nearest first
static int aircraftInRange = -1;  // -1 until the first list arrives
// Range chosen with "Bereik vergroten" on the radar (#82), 0 when the active
// profile's range applies. Only for this session: it is not saved, and a
// switch to another profile goes back to that profile's range.
static int sessionRangeKm = 0;

static int activeRangeKm() {
  if (sessionRangeKm > 0) return sessionRangeKm;
  const Profile* p = profiles.active();
  return p != nullptr ? p->rangeKm : kRadarDefaultRangeKm;
}

// "Bereik vergroten" on the radar: one step larger (20, 40, 80 km). The old
// list was fetched for the smaller range, so the radar waits for the next one;
// a new range makes the fetch run at once.
static void onRangeRequest(int nextRangeKm) {
  Serial.printf("Range: %d km for this session\n", nextRangeKm);
  sessionRangeKm = nextRangeKm;
  radarSetRange(nextRangeKm);
  radarSetHasData(false);
  aircraftInRange = -1;
}

// Settings screen (#58, #21). Brightness and night mode live in their own
// store; night mode (#23) reads settingsStore.get().nightAuto once it exists.
// The range is saved per location profile.
static SettingsStore settingsStore;
static_assert(PROFILE_MAX_COUNT == kSettingsMaxProfiles,
              "the settings screen must hold every profile");

static void loadSettings(SettingsDraft& d) {
  const auto& list = profiles.profiles();
  d.profileCount = static_cast<int>(list.size());
  d.activeProfile = profiles.activeIndex();
  for (int i = 0; i < d.profileCount; i++) {
    settingsCopyName(list[i].name.c_str(), d.names[i]);
    d.rangeKm[i] = list[i].rangeKm;
  }
  d.device = settingsStore.get();
}

// The settings screen closed: save only what really changed, because every
// flash write can disturb the display for a moment (#173).
static void onSettingsDone(const SettingsDraft& result) {
  SettingsDraft saved;
  loadSettings(saved);
  const SettingsChanges changes = settingsDiff(saved, result);
  displaySetBacklight(static_cast<uint8_t>(result.device.brightness));
  if (!changes.any()) return;
  const int rangeBefore = activeRangeKm();
  for (int i = 0; i < result.profileCount; i++) {
    if (!changes.rangeChanged[i]) continue;
    Profile p = profiles.profiles()[i];
    p.rangeKm = static_cast<uint8_t>(result.rangeKm[i]);
    profiles.update(i, p);  // Tells the radar when this is the active profile
  }
  if (changes.activeChanged) profiles.setActive(result.activeProfile);
  if (changes.deviceChanged) settingsStore.save(result.device);
  // Like "Bereik vergroten": the old list was for the old range, wait for
  // the next one instead of showing "no aircraft".
  if (activeRangeKm() != rangeBefore) {
    radarSetHasData(false);
    aircraftInRange = -1;
  }
}

static SetupPortal setupPortal;
static bool showSetup = false;
static StatusTracker statusTracker;

// The result of the first-time setup becomes the first location profile.
// Coordinates are filled in by resolveCoordinates() once Wi-Fi is up, because
// the setup portal runs without internet.
static void saveSetup(const SetupResult& r) {
  Profile p;
  p.name = r.profileName.c_str();
  p.ssid = r.ssid.c_str();
  p.password = r.password.c_str();
  p.postcode = r.postcode.c_str();
  if (profiles.add(p) < 0) Serial.println("Setup: could not save profile");
  wifi.setNetworks(profiles.networks());
  wifi.begin();
}

// Status screens (#79): setup, "Verbinden met wifi" and "Geen wifi" appear
// and disappear by themselves, StatusTracker decides which one.
static void retryWifi() {
  statusTracker.retry();
  wifi.retryNow();
}

static void openSetup() {
  if (!setupPortal.active()) setupPortal.begin(saveSetup);
}

static void updateStatus() {
  StatusInput in;
  in.setupActive = setupPortal.active();
  in.wifi = wifi.status();
  if (timeSync.hasTime()) {
    const time_t now = time(nullptr);
    tm local;
    localtime_r(&now, &local);
    in.minuteOfDay = local.tm_hour * 60 + local.tm_min;
  }
  statusScreenUpdate(statusTracker.update(in, millis()), setupPortal.apName(),
                     setupPortal.address());
}

// Looks up the coordinates of profiles that have a postcode but no
// coordinates yet (for example the one from first-time setup). Retries slowly.
static void resolveCoordinates(bool wifiConnected) {
  static uint32_t lastTry = 0;
  if (!wifiConnected || (lastTry != 0 && millis() - lastTry < 30000)) return;
  for (size_t i = 0; i < profiles.profiles().size(); i++) {
    Profile p = profiles.profiles()[i];
    if (p.postcode.length() == 0 || p.lat != 0.0f || p.lon != 0.0f) continue;
    lastTry = millis();
    float lat = 0.0f, lon = 0.0f;
    if (geocodePostcode(p.postcode, lat, lon) == geocoder::Result::Ok) {
      p.lat = lat;
      p.lon = lon;
      profiles.update(i, p);
      Serial.printf("Profile %u: %s is at %.5f, %.5f\n", (unsigned)i,
                    p.postcode.c_str(), lat, lon);
    } else {
      Serial.printf("Profile %u: postcode lookup failed, will retry\n", (unsigned)i);
    }
    return;  // one lookup per call keeps the loop responsive
  }
}

// Feeds the clock screen: local time (once the RTC or NTP gave one) and the
// name of the active location profile. The number of aircraft is not known
// until the ADS-B data arrives (#11), so the button reads "Naar radar".
static void updateClock() {
  ClockData data;
  if (timeSync.hasTime()) {
    const time_t now = time(nullptr);
    tm local;
    localtime_r(&now, &local);
    clocklogic::setTime(data, local);
  }
  const Profile* profile = profiles.active();
  data.profileName = profile != nullptr ? profile->name.c_str() : "";
  data.aircraftCount = aircraftInRange;
  clockScreenUpdate(data);
}

#if !defined(FAKE_AIRCRAFT)
// Empties the radar and the count on the clock, for example when the active
// profile moves to another place. The count reads "unknown" until the first
// list of the new place arrives.
static void clearAircraft() {
  aircraftList.count = 0;
  aircraftList.total = 0;
  radarSetAircraft(aircraftList.items, 0);
  radarSetHasData(false);  // No "no aircraft" message while the new list loads.
  aircraftInRange = -1;
}
#endif

// Aircraft around the active profile. The fetch runs in its own task; here we
// only tell it where to look and hand new lists to the radar.
static void updateAircraft() {
  const Profile* p = profiles.active();
  const int rangeKm = activeRangeKm();
#if defined(FAKE_AIRCRAFT)
  // Build flag FAKE_AIRCRAFT (env waveshare_s3_lcd_21_fake): play back the
  // recording around its own center, without network.
  static FakeAircraftSource fake;
  if (!fake.update(millis(), FakeAircraftSource::kLat, FakeAircraftSource::kLon, aircraftList)) {
    if (fake.failedFrame() >= 0) {
      Serial.printf("Fake aircraft: frame %d of the recording could not be read\n",
                    fake.failedFrame());
    }
    return;
  }
#else
  const bool hasLocation = p != nullptr && (p->lat != 0.0f || p->lon != 0.0f);
  // Another place (new profile or new postcode): the old aircraft go at once.
  static aircraftfetch::PlaceWatch place;
  if (place.changed(hasLocation, hasLocation ? p->lat : 0.0f, hasLocation ? p->lon : 0.0f)) {
    clearAircraft();
  }
  aircraftClient.setTarget(wifi.isConnected(), hasLocation, hasLocation ? p->lat : 0.0f,
                           hasLocation ? p->lon : 0.0f, rangeKm);
  if (!aircraftClient.takeList(aircraftList)) return;
#endif
  radarSetAircraft(aircraftList.items, static_cast<int>(aircraftList.count));
  listScreenSetAircraft(aircraftList.items, static_cast<int>(aircraftList.count), rangeKm);
  radarSetHasData(true);
  aircraftInRange =
      radarCountAircraft(aircraftList.items, static_cast<int>(aircraftList.count), rangeKm);
}

// Weather for the active profile, once its postcode has coordinates, and the
// weather screen that shows it. The screen is refreshed every loop, which is
// cheap: it only redraws what changed.
static void updateWeather() {
  const Profile* p = profiles.active();
  const bool hasLocation = p != nullptr && (p->lat != 0.0f || p->lon != 0.0f);
  weatherClient.update(wifi.isConnected(), hasLocation, hasLocation ? p->lat : 0.0f,
                       hasLocation ? p->lon : 0.0f);
  WeatherScreenData data;
  data.profileName = p != nullptr ? p->name.c_str() : "";
  data.weather = weatherClient.weather();
  weatherScreenUpdate(data);
}

void setup() {
  Serial.begin(115200);
  // Give the USB CDC serial port time to enumerate before the first message.
  delay(1500);

  Serial.println("Flight Radar " FW_VERSION " starting");
  Serial.printf("Chip: %s, rev %d, %d MHz\n", ESP.getChipModel(),
                ESP.getChipRevision(), ESP.getCpuFreqMHz());
  Serial.printf("Flash: %u MB\n", ESP.getFlashChipSize() / (1024 * 1024));
  if (psramFound()) {
    Serial.printf("PSRAM: %u MB\n", ESP.getPsramSize() / (1024 * 1024));
  } else {
    Serial.println("PSRAM: not found");
  }

  // Known networks come from the location profiles. With no profiles,
  // begin() falls back to secrets.h.
  profiles.begin();
  settingsStore.begin();
  profiles.onChange([](int index, const Profile& p) {
    // The radar, clock and weather will subscribe here to jump to the new
    // location (name, coordinates and range).
    Serial.printf("Profile: switched to %d (%s), range %u km\n", index,
                  p.name.c_str(), p.rangeKm);
    sessionRangeKm = 0;
    radarSetRange(p.rangeKm);
  });
#if !defined(WIFI_SSID)
  // No profile and no secrets.h fallback: first-time setup via phone.
  showSetup = profiles.profiles().empty();
#endif
  profileWeb.onProfilesChanged([]() { wifi.setNetworks(profiles.networks()); });
  if (!showSetup) {
    wifi.setNetworks(profiles.networks());
    wifi.begin();
  }

  if (!displayInit()) {
    Serial.println("Display init failed");
    return;
  }
#if !defined(FAKE_AIRCRAFT)
  aircraftClient.begin();
#endif
  timeSync.begin();  // I2C is up now, read the RTC
  navInit();
  if (profiles.active() != nullptr) radarSetRange(profiles.active()->rangeKm);
  radarOnRangeRequest(onRangeRequest);
  settingsScreenOnLoad(loadSettings);
  settingsScreenOnDone(onSettingsDone);
  settingsScreenOnBrightness([](int percent) { displaySetBacklight(static_cast<uint8_t>(percent)); });
  if (showSetup) setupPortal.begin(saveSetup);
  statusScreenOnRetry(retryWifi);
  statusScreenOnSetup(openSetup);
  updateStatus();
  lv_timer_handler();  // Draw the first frame before the backlight comes on.
  displaySetBacklight(static_cast<uint8_t>(settingsStore.get().brightness));
  Serial.println("Display ready");
}

void loop() {
  // The setup portal runs its own access point; scanning meanwhile would
  // disturb it. saveSetup() starts Wi-Fi again when the user is done.
  if (!setupPortal.active()) wifi.update();
  setupPortal.update();
  timeSync.update(wifi.isConnected());
  // The active profile follows the connected network.
  profiles.onWifiChanged(wifi.isConnected() ? String(wifi.status().ssid.c_str()) : String());
  profileWeb.update(wifi.isConnected());
  resolveCoordinates(wifi.isConnected());
  updateWeather();
  updateAircraft();
  updateClock();
  updateStatus();
  displayUpdate();
  static uint32_t lastLog = 0;
  if (millis() - lastLog >= 5000) {
    lastLog = millis();
    Serial.printf("alive, uptime %lu s, wifi %d\n", millis() / 1000,
                  (int)wifi.status().state);
  }
  delay(5);
}
