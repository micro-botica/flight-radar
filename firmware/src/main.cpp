#include <Arduino.h>
#include <lvgl.h>
#include <time.h>

#include <string_view>

#if __has_include("secrets.h")
#include "secrets.h"
#endif

#include "data/aircraft_client.h"
#include "data/aircraft_fetch_core.h"
#include "data/arduino_wifi_driver.h"
#include "data/background_fetcher.h"
#include "data/fake_aircraft_source.h"
#include "data/fake_busy_sky.h"
#include "data/fetch_health.h"
#include "data/geocoder.h"
#include "data/ip_location.h"
#include "data/ota_web.h"
#include "data/profile_store.h"
#include "data/profile_web.h"
#include "data/settings_store.h"
#include "data/time_sync.h"
#include "data/tls_memory.h"
#include "data/update_guard.h"
#include "data/web_pin.h"
#include "data/weather_client.h"
#include "data/wifi_manager.h"
#include "fw_version.h"
#include "model/list_memory.h"
#include "setup/setup_portal.h"
#include "ui/clock_screen.h"
#include "ui/detail_card.h"
#include "ui/display.h"
#include "ui/list_screen.h"
#include "ui/navigation.h"
#include "ui/profile_link_logic.h"
#include "ui/profile_qr.h"
#include "ui/radar_no_data_logic.h"
#include "ui/radar_screen.h"
#include "ui/settings_screen.h"
#include "ui/status_screen.h"
#include "ui/version_page.h"
#include "ui/weather_screen.h"

static ArduinoWifiDriver wifiDriver;
static ArduinoWifiClock wifiClock;
static WifiManager wifi(wifiDriver, wifiClock);
static ProfileStore profiles;
static WebPin webPin;  // PIN for the web pages (#200)
static ProfileWeb profileWeb(profiles, webPin);
static OtaWeb otaWeb;  // Firmware update over Wi-Fi (#25)
static TimeSync timeSync;
// Postcode lookup, IP location and weather, in a task of their own (#190).
static BackgroundFetcher backgroundFetcher;
static WeatherClient weatherClient(backgroundFetcher);
static AircraftClient aircraftClient;
// Newest list, nearest first. In PSRAM (#231), set once in setup().
static AircraftList* aircraftList = nullptr;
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

// No new aircraft data for a while: grey on the radar, in the list and on the
// detail card (style guide, "Vliegtuigen zonder nieuwe gegevens").
static void setAircraftStale(bool stale) {
  radarSetStale(stale);
  listScreenSetStale(stale);
  detailCardSetStale(stale);
}

// Empties the radar, the list and the count on the clock, for example when the
// active profile moves to another place or the range changes. The radar shows
// "Vliegtuigen zoeken" and the count reads "unknown" until the first list for
// the new place and range arrives.
static void clearAircraft() {
  if (aircraftList != nullptr) {
    aircraftList->count = 0;
    aircraftList->total = 0;
  }
  radarSetAircraft(nullptr, 0);
  detailCardSetAircraft(nullptr, 0, activeRangeKm());  // Closes the card
  radarSetHasData(false);  // No "no aircraft" message while the new list loads.
  setAircraftStale(false);
  listScreenClear();
  aircraftInRange = -1;
}

// "Bereik vergroten" on the radar: one step larger (20, 40, 80 km). The old
// list was fetched for the smaller range, so it goes and the radar shows
// "Vliegtuigen zoeken" until the next one (#174); a new range makes the fetch
// run at once.
static void onRangeRequest(int nextRangeKm) {
  Serial.printf("Range: %d km for this session\n", nextRangeKm);
  sessionRangeKm = nextRangeKm;
  radarSetRange(nextRangeKm);
  clearAircraft();
}

// Settings screen (#58, #21, #23). Brightness and night mode live in their own
// store, the range is saved per location profile.
static SettingsStore settingsStore;
// What the settings screen opened with, to see what the user changed.
static SettingsDraft settingsOpened;
static_assert(PROFILE_MAX_COUNT == kSettingsMaxProfiles,
              "the settings screen must hold every profile");

static void loadSettings(SettingsDraft& d) {
  const auto& list = profiles.profiles();
  d.profileCount = static_cast<int>(list.size());
  d.activeProfile = profiles.activeIndex();
  for (int i = 0; i < d.profileCount; i++) {
    settingsCopyName(list[i].name.c_str(), d.names[i]);
    // The active profile shows the range on the radar, which "Bereik
    // vergroten" may have changed for this session.
    d.rangeKm[i] = i == d.activeProfile ? activeRangeKm() : list[i].rangeKm;
  }
  d.device = settingsStore.get();
  settingsOpened = d;
}

// The settings screen closed: save only what the user changed, because every
// flash write can disturb the display for a moment (#173).
static void onSettingsDone(const SettingsDraft& result) {
  // Another number of profiles means the list changed on the phone while the
  // screen was open: then settingsDiff() leaves the profiles alone.
  settingsOpened.profileCount = static_cast<int>(profiles.profiles().size());
  const SettingsChanges changes = settingsDiff(settingsOpened, result);
  displaySetBacklight(static_cast<uint8_t>(result.device.brightness));
  if (!changes.any()) return;
  const int rangeBefore = activeRangeKm();
  for (int i = 0; i < result.profileCount; i++) {
    if (!changes.rangeChanged[i]) continue;
    if (i == profiles.activeIndex()) {
      sessionRangeKm = 0;  // The chosen range replaces "Bereik vergroten"
      radarSetRange(result.rangeKm[i]);
    }
    Profile p = profiles.profiles()[i];
    if (p.rangeKm == result.rangeKm[i]) continue;  // Nothing to write
    p.rangeKm = static_cast<uint8_t>(result.rangeKm[i]);
    profiles.update(i, p);  // Tells the radar when this is the active profile
  }
  if (changes.activeChanged) profiles.setActive(result.activeProfile);
  if (changes.deviceChanged) settingsStore.save(result.device);
  // Like "Bereik vergroten": the old list was for the old range.
  if (activeRangeKm() != rangeBefore) clearAircraft();
}

// Estimate of the location from the IP address (#71) and the last postcode
// lookup result per profile, for the "Locatie geschat" notice.
static iplocation::Locator ipLocator;
static geocoder::Result postcodeResult[PROFILE_MAX_COUNT] = {};

static SetupPortal setupPortal;
static bool showSetup = false;
static bool displayStarted = false;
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

static_assert(std::string_view(kProfilePageName).substr(0, sizeof("flightradar") - 1) ==
                  ProfileWeb::kHostname,
              "the name next to the QR code must be the name of the profile page");

// The QR code to the profile page on the settings screen (#202) follows the
// address of the board. The PIN of the page (#200) is not part of it.
static void updateProfileLink() {
  static uint32_t shown = 0;
  const IPAddress ip = wifi.isConnected() ? WiFi.localIP() : IPAddress();
  const uint32_t address = static_cast<uint32_t>(ip);
  if (address == shown) return;
  shown = address;
  profileQrSetAddress(address != 0 ? ip.toString().c_str() : "");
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
                     setupPortal.password(), setupPortal.address());
}

// A new version comes in over Wi-Fi (#25). The loop stands still until it is
// in, so no weather, postcode or IP lookup starts either. The aircraft have
// their own task: stop that, and wait for a request that is still running,
// which holds the memory of a TLS connection.
static void showUpdate(int percent) {
  if (!displayStarted) return;
  StatusView view;
  view.kind = StatusKind::Updating;
  view.percent = percent;
  statusScreenUpdate(view, "", "", "");
  lv_refr_now(nullptr);  // Only draws, a touch does nothing meanwhile
}

static void onUpdateBegin() {
  aircraftClient.setPaused(true);
  showUpdate(0);
  const uint32_t start = millis();
  while (aircraftClient.status().fetchingForMs > 0 &&
         millis() - start < fetchbudget::kAttemptMs) {
    delay(20);
  }
}

// The status screen goes away by itself in updateStatus().
static void onUpdateFailed() { aircraftClient.setPaused(false); }

// Looks up the coordinates of profiles that have a postcode but no
// coordinates yet (for example the one from first-time setup). After a
// failure it waits 30 s, then twice as long each time up to 10 min (#14).
// The lookup runs in the background task (#190): this only asks for it and
// stores the answer, one profile at a time.
static void resolveCoordinates(bool wifiConnected) {
  static const fetchhealth::Policy policy = {0, 30000, 10UL * 60UL * 1000UL, 30000};
  static fetchhealth::Backoff backoff(policy);
  static uint32_t lastTry = 0;
  static uint32_t waitMs = 0;
  BackgroundFetcher::PostcodeResult r;
  if (backgroundFetcher.takePostcode(r)) {
    lastTry = millis();
    const size_t i = static_cast<size_t>(r.profileIndex);
    // The profile may have been changed or deleted during the lookup: only
    // store the answer when it still has the same postcode and no location.
    const bool current = r.profileIndex >= 0 && i < profiles.profiles().size() &&
                         profiles.profiles()[i].postcode == r.postcode;
    if (current && i < PROFILE_MAX_COUNT) postcodeResult[i] = r.result;
    if (r.result == geocoder::Result::Ok) {
      backoff.reset();
      waitMs = policy.minGapMs;
      Profile p = current ? profiles.profiles()[i] : Profile();
      if (current && p.lat == 0.0f && p.lon == 0.0f) {
        p.lat = r.lat;
        p.lon = r.lon;
        profiles.update(i, p);
        Serial.printf("Profile %u: %s is at %.5f, %.5f\n", (unsigned)i, r.postcode, r.lat, r.lon);
      } else {
        Serial.printf("Profile %u: changed during the postcode lookup, answer dropped\n",
                      (unsigned)i);
      }
    } else {
      waitMs = backoff.next(fetchhealth::State::ServerError, 0, esp_random());
      Serial.printf("Profile %u: postcode lookup failed, retry in %lu s\n", (unsigned)i,
                    (unsigned long)(waitMs / 1000));
    }
    return;
  }
  if (backgroundFetcher.busy(bgjobs::Kind::Postcode)) return;  // Still looking up
  if (!wifiConnected || (lastTry != 0 && millis() - lastTry < waitMs)) return;
  for (size_t i = 0; i < profiles.profiles().size(); i++) {
    const Profile& p = profiles.profiles()[i];
    if (p.postcode.length() == 0 || p.lat != 0.0f || p.lon != 0.0f) continue;
    if (backgroundFetcher.requestPostcode(static_cast<int>(i), p.postcode.c_str())) {
      lastTry = millis();
      Serial.printf("Profile %u: looking up %s\n", (unsigned)i, p.postcode.c_str());
    }
    return;  // One lookup at a time
  }
}

// Location via IP as a fallback (#71): while the active profile has no
// coordinates (no postcode, or the lookup failed), the radar and the weather
// use an estimate from the IP address. It is never saved into a profile, and
// the postcode location takes over as soon as it is known.
static iplocation::Home currentHome() {
  const Profile* p = profiles.active();
  const bool has = p != nullptr && (p->lat != 0.0f || p->lon != 0.0f);
  return iplocation::chooseHome(has, has ? p->lat : 0.0f, has ? p->lon : 0.0f, ipLocator);
}

static void updateLocation() {
  const iplocation::Home before = currentHome();
  const bool needed = !before.valid || before.estimated;
  // The request runs in the background task (#190). shouldFetch() is asked
  // every loop, also while a request runs, so it sees every new connection.
  BackgroundFetcher::IpResult ip;
  if (backgroundFetcher.takeIpLocation(ip)) {
    ipLocator.onResult(ip.ok, ip.lat, ip.lon, millis());
    if (ip.ok) {
      Serial.printf("IP location: about %.2f, %.2f (estimated)\n", ip.lat, ip.lon);
    } else {
      Serial.println("IP location: failed, will retry");
    }
  }
  if (ipLocator.shouldFetch(wifi.isConnected(), needed, millis()) &&
      !backgroundFetcher.busy(bgjobs::Kind::IpLocation)) {
    backgroundFetcher.requestIpLocation();
  }
  const Profile* p = profiles.active();
  const int index = profiles.activeIndex();
  const bool hasPostcode = p != nullptr && p->postcode.length() > 0;
  const geocoder::Result lookup = index >= 0 && index < static_cast<int>(PROFILE_MAX_COUNT)
                                      ? postcodeResult[index]
                                      : geocoder::Result::Ok;
  radarSetLocationEstimated(currentHome().estimated, iplocation::noticeTitle(hasPostcode, lookup));
  // "Postcode opzoeken" under "Vliegtuigen zoeken" (#174) while the postcode
  // of the active profile has no coordinates yet and was not found to be
  // unknown. resolveCoordinates() keeps trying meanwhile.
  const bool lookingUp = wifi.isConnected() && hasPostcode && p->lat == 0.0f && p->lon == 0.0f &&
                         lookup != geocoder::Result::NotFound;
  radarSetLookingUpPostcode(lookingUp);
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
  data.webPin = webPin.pin();
  clockScreenUpdate(data);
  radarSetClock(data);  // The time top right on the radar
  // Night mode (#23): from the local time, so it also works without Wi-Fi
  // once the RTC gave the time.
  navSetNight(nightModeActive(settingsStore.get().nightAuto, data.timeValid,
                              data.hour * 60 + data.minute));
}

#if !defined(FAKE_AIRCRAFT)
// When the last list arrived, to grey out and then take off old aircraft (#14).
static fetchhealth::Health aircraftHealth;

// "Opnieuw" in "Geen gegevens" (#14): fetch again now.
static void onRetryAircraft() {
  Serial.println("Aircraft: Opnieuw tapped");
  aircraftClient.retryNow();
}
#endif

// Aircraft around the active profile. The fetch runs in its own task; here we
// only tell it where to look and hand new lists to the radar.
static void updateAircraft() {
  if (aircraftList == nullptr) return;  // No memory, logged in setup()
  const int rangeKm = activeRangeKm();
  bool hasData = true;
#if defined(FAKE_BUSY_SKY)
  // Build flag FAKE_BUSY_SKY (env waveshare_s3_lcd_21_busy): a busy sky of
  // made-up aircraft around the recording's center, without network (#81).
  static uint32_t lastBusy = 0;
  static bool busyStarted = false;
  const uint32_t nowMs = millis();
  if (busyStarted && nowMs - lastBusy < kBusySkyIntervalMs) return;
  busyStarted = true;
  lastBusy = nowMs;
  fakeBusySky(FakeAircraftSource::kLat, FakeAircraftSource::kLon,
              static_cast<float>(nowMs) / 1000.0f, *aircraftList);
#elif defined(FAKE_AIRCRAFT)
  // Build flag FAKE_AIRCRAFT (env waveshare_s3_lcd_21_fake): play back the
  // recording around its own center, without network.
  static FakeAircraftSource fake;
  if (!fake.update(millis(), FakeAircraftSource::kLat, FakeAircraftSource::kLon, *aircraftList)) {
    if (fake.failedFrame() >= 0) {
      Serial.printf("Fake aircraft: frame %d of the recording could not be read\n",
                    fake.failedFrame());
    }
    return;
  }
#else
  const iplocation::Home home = currentHome();
  // Another place (new profile, new postcode, or the postcode replacing the
  // estimate) or another range: the old aircraft go at once.
  static aircraftfetch::PlaceWatch place;
  if (place.changed(home.valid, home.lat, home.lon, rangeKm)) {
    clearAircraft();
    aircraftHealth.forget();
  }
  aircraftClient.setTarget(wifi.isConnected(), home.valid, home.lat, home.lon, rangeKm);
  // "Geen gegevens" (7g, #14): the reason, the countdown and the button follow
  // from what the fetch task reports (rules in radar_no_data_logic.h). The
  // radar shows it once no aircraft are left. The list is taken first: a
  // list and its state "ok" are set together, so they always agree here.
  const bool gotList = aircraftClient.takeList(*aircraftList);
  const AircraftClient::Status status = aircraftClient.status();
  RadarFetchStatus fetch;
  fetch.state = status.state;
  fetch.attempting = status.attempting;
  fetch.fetchingForMs = status.fetchingForMs;
  fetch.retryInMs = status.retryInMs;
  const RadarNoDataView noData = radarNoDataView(fetch);
  radarSetNoData(noData.failing, noData.line, noData.button);
  listScreenSetNoData(noData.failing);  // An empty list then means "unknown", not 0
  static bool failing = false;  // Fetching fails (see below)
  if (!gotList) {
    // Fetching fails (no internet, no answer, rate limited, or 8 s without
    // an answer): an empty radar no longer means "nothing flies", so no
    // "Geen vliegtuigen in bereik" (#14). The aircraft stay for now.
    if (noData.failing && !failing) {
      radarSetHasData(false);
      Serial.printf("Aircraft: Geen gegevens (%s)\n", fetchhealth::stateName(status.state));
    }
    failing = noData.failing;
    // No new list: the aircraft on screen stand still and drift away from
    // their real position. Grey after 30 s, off the radar after 60 s (style
    // guide, "Vliegtuigen zonder nieuwe gegevens").
    const RadarAircraftAge age = radarAircraftAge(
        aircraftHealth.everOk(), aircraftHealth.ageMs(millis()), aircraftfetch::kIntervalMs);
    setAircraftStale(age == RadarAircraftAge::Grey);
    if (age == RadarAircraftAge::Gone) {
      Serial.printf("Aircraft: no new list for %lu s (%s), radar cleared\n",
                    (unsigned long)(radarGoneAfterMs(aircraftfetch::kIntervalMs) / 1000),
                    fetchhealth::stateName(status.state));
      clearAircraft();
      aircraftHealth.forget();
    }
    return;
  }
  aircraftHealth.set(fetchhealth::State::Ok, millis());
  setAircraftStale(false);
  failing = noData.failing;
  hasData = aircraftfetch::radarHasData(true, status.state);
#endif
  radarSetAircraft(aircraftList->items, static_cast<int>(aircraftList->count));
  listScreenSetAircraft(aircraftList->items, static_cast<int>(aircraftList->count), rangeKm);
  detailCardSetAircraft(aircraftList->items, static_cast<int>(aircraftList->count), rangeKm);
  radarSetHasData(hasData);
  aircraftInRange =
      radarCountAircraft(aircraftList->items, static_cast<int>(aircraftList->count), rangeKm);
}

// Weather for the active profile, once its postcode has coordinates, and the
// weather screen that shows it. The screen is refreshed every loop, which is
// cheap: it only redraws what changed.
static void updateWeather() {
  const Profile* p = profiles.active();
  const iplocation::Home home = currentHome();
  // When the aircraft work again after a failure, the weather tries early (#236).
  weatherClient.update(wifi.isConnected(), home.valid, home.lat, home.lon,
                       aircraftClient.status().state);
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

  updateguard::begin();
  tlsReserveMemory();
  aircraftList = allocateList<AircraftList>(1);
  if (aircraftList == nullptr) Serial.println("Aircraft: no memory for the list");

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
  webPin.begin();  // Before Wi-Fi: a new PIN uses the entropy source on its own.
  profileWeb.onProfilesChanged([]() { wifi.setNetworks(profiles.networks()); });
  if (!showSetup) {
    wifi.setNetworks(profiles.networks());
    wifi.begin();
  }

  otaWeb.onBegin(onUpdateBegin);
  otaWeb.onProgress(showUpdate);
  otaWeb.onFailed(onUpdateFailed);
  otaWeb.begin(profileWeb.server());
  displayStarted = displayInit();
  if (!displayStarted) {
    Serial.println("Display init failed");
    return;
  }
#if !defined(FAKE_AIRCRAFT)
  aircraftClient.begin();
#endif
  backgroundFetcher.begin();
  timeSync.begin();  // I2C is up now, read the RTC
  navInit();
  if (profiles.active() != nullptr) radarSetRange(profiles.active()->rangeKm);
  radarOnRangeRequest(onRangeRequest);
  versionPageSet(FW_VERSION, FW_BUILD_DATE);
  settingsScreenOnLoad(loadSettings);
  settingsScreenOnDone(onSettingsDone);
  settingsScreenOnBrightness([](int percent) { displaySetBacklight(static_cast<uint8_t>(percent)); });
#if !defined(FAKE_AIRCRAFT)
  radarOnRetry(onRetryAircraft);
#endif
  if (showSetup) setupPortal.begin(saveSetup);
  statusScreenOnRetry(retryWifi);
  statusScreenOnSetup(openSetup);
  updateClock();  // Also day or night, so the first frame has the right colors
  updateStatus();
  lv_timer_handler();  // Draw the first frame before the backlight comes on.
  displaySetBacklight(static_cast<uint8_t>(settingsStore.get().brightness));
  Serial.println("Display ready");
}

void loop() {
  const uint32_t loopStart = millis();
  // The setup portal runs its own access point; scanning meanwhile would
  // disturb it. saveSetup() starts Wi-Fi again when the user is done.
  if (!setupPortal.active()) wifi.update();
  setupPortal.update();
  timeSync.update(wifi.isConnected());
  // The active profile follows the connected network.
  profiles.onWifiChanged(wifi.isConnected() ? String(wifi.status().ssid.c_str()) : String());
  otaWeb.setSetupActive(setupPortal.active());
  profileWeb.update(wifi.isConnected());
  resolveCoordinates(wifi.isConnected());
  updateLocation();
  updateWeather();
  updateAircraft();
  updateClock();
  updateStatus();
  updateProfileLink();
  displayUpdate();
  updateguard::update(displayStarted, displayTouchStarted());
  // A loop that takes this long makes the screen stutter (#190): log it, so
  // the board test can see what blocked.
  const uint32_t loopMs = millis() - loopStart;
  if (loopMs >= 200) Serial.printf("Loop: blocked for %lu ms\n", (unsigned long)loopMs);
  static uint32_t lastLog = 0;
  if (millis() - lastLog >= 5000) {
    lastLog = millis();
    Serial.printf("alive, uptime %lu s, wifi %d\n", millis() / 1000,
                  (int)wifi.status().state);
  }
  delay(5);
}
