// Flight Radar simulator: runs the firmware UI from firmware/src/ui on a PC
// or in the browser (Emscripten), with SDL2 for the window and the mouse.
//
// Only code that does not depend on Arduino can run here. Screens get their
// data through plain structs, so the simulator can feed them mock data.

#include <SDL.h>
#include <lvgl.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "data/aircraft_fetch_core.h"
#include "data/aircraft_motion.h"
#include "data/fake_busy_sky.h"
#include "data/fake_aircraft_source.h"
#include "data/wifi_manager.h"
#include "sim_tick.h"
#include "ui/clock_screen.h"
#include "ui/detail_card.h"
#include "ui/list_screen.h"
#include "ui/navigation.h"
#include "ui/profile_qr.h"
#include "ui/radar_no_data_logic.h"
#include "ui/radar_screen.h"
#include "ui/settings_screen.h"
#include "ui/status_screen.h"
#include "ui/sweep_logic.h"
#include "ui/theme.h"
#include "ui/touch_feel.h"
#include "ui/version_page.h"
#include "ui/weather_screen.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace {

constexpr int kSize = theme::kScreenSize;

SDL_Window* window = nullptr;
SDL_Renderer* renderer = nullptr;
SDL_Texture* texture = nullptr;
lv_color_t framebuffer[kSize * kSize];
lv_color_t drawBuffer[kSize * 60];

// Pointer states in the order they happened. LVGL reads the pointer only
// every few milliseconds, so a quick click (press and release between two
// reads) would otherwise be lost. readPointer() keeps every press and
// release, but jumps straight to the latest position in between.
struct PointerState {
  int x;
  int y;
  bool pressed;
};
constexpr int kQueueSize = 256;
PointerState queue[kQueueSize];
int queueHead = 0;
int queueCount = 0;
PointerState last = {0, 0, false};
bool running = true;

// Time source for everything in the simulator (LVGL tick, aircraft, Wi-Fi).
// Normally the real time. In capture mode (SIM_CAPTURE, see runCapture()) a
// virtual clock that moves a fixed step per loop, so every run of the
// capture gives the same pictures, however fast the computer is.
bool virtualTime = false;
uint32_t virtualMs = 1000;
constexpr uint32_t kCaptureStepMs = 20;

uint32_t nowMs() { return virtualTime ? virtualMs : SDL_GetTicks(); }

// Which time it is in the simulator (#23): the PC's own time, an afternoon
// (14:32) or a night (23:48), to see day and night mode at any moment. Chosen
// with the buttons under the preview or SIM_NIGHT=1. Both run on.
enum class SimTime { Real, Day, Night };
SimTime simTime = SimTime::Real;
uint32_t simTimeStartMs = 0;

// Local time for the clock, night mode and the status screens: the PC's time,
// or a fixed time that runs on. Capture mode always uses the afternoon.
tm localNow() {
  tm local{};
  if (virtualTime || simTime != SimTime::Real) {
    const bool night = simTime == SimTime::Night;
    local.tm_year = 2026 - 1900;
    local.tm_mon = 5;  // June
    local.tm_mday = 16;
    local.tm_hour = night ? 23 : 14;
    local.tm_min = night ? 48 : 32;
    local.tm_sec = static_cast<int>((nowMs() - simTimeStartMs) / 1000);
    local.tm_isdst = -1;
    std::mktime(&local);  // Normalizes the seconds and fills in the weekday
    return local;
  }
  const time_t now = std::time(nullptr);
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  return local;
}

void pushPointer(int x, int y, bool pressed) {
  if (queueCount == kQueueSize) {  // Drop the oldest, keep the newest
    queueHead = (queueHead + 1) % kQueueSize;
    queueCount--;
  }
  queue[(queueHead + queueCount) % kQueueSize] = {x, y, pressed};
  queueCount++;
}

// Native only: SIM_SCREENSHOT=file.bmp saves one frame after SIM_FRAMES loops
// and exits, so the UI can be checked without a screen.
const char* screenshotPath = nullptr;
int framesLeft = 0;

void present() {
  SDL_UpdateTexture(texture, nullptr, framebuffer, kSize * sizeof(lv_color_t));
  SDL_RenderClear(renderer);
  SDL_RenderCopy(renderer, texture, nullptr, nullptr);
  SDL_RenderPresent(renderer);
}

void flush(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* pixels) {
  const int width = lv_area_get_width(area);
  for (int y = area->y1; y <= area->y2; y++) {
    lv_color_t* row = &framebuffer[y * kSize + area->x1];
    for (int x = 0; x < width; x++) row[x] = *pixels++;
  }
  if (lv_disp_flush_is_last(drv)) present();
  lv_disp_flush_ready(drv);
}

void readPointer(lv_indev_drv_t*, lv_indev_data_t* data) {
  // Take the next state, then skip ahead over states with the same pressed
  // flag: moves are collapsed to the latest position (no lag behind the
  // mouse), but every press and release is still seen by LVGL.
  if (queueCount > 0) {
    last = queue[queueHead];
    queueHead = (queueHead + 1) % kQueueSize;
    queueCount--;
    while (queueCount > 0 && queue[queueHead].pressed == last.pressed) {
      last = queue[queueHead];
      queueHead = (queueHead + 1) % kQueueSize;
      queueCount--;
    }
  }
  data->point.x = static_cast<lv_coord_t>(last.x);
  data->point.y = static_cast<lv_coord_t>(last.y);
  data->state = last.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void handleEvents() {
  SDL_Event e;
  while (SDL_PollEvent(&e)) {
    switch (e.type) {
      case SDL_QUIT: running = false; break;
      case SDL_MOUSEMOTION:
        pushPointer(e.motion.x, e.motion.y, (e.motion.state & SDL_BUTTON_LMASK) != 0);
        break;
      case SDL_MOUSEBUTTONDOWN:
        if (e.button.button == SDL_BUTTON_LEFT) pushPointer(e.button.x, e.button.y, true);
        break;
      case SDL_MOUSEBUTTONUP:
        if (e.button.button == SDL_BUTTON_LEFT) pushPointer(e.button.x, e.button.y, false);
        break;
      default: break;
    }
  }
}

// Native test mode: SIM_SWIPE=left|right|up|down drags across the screen
// over a few frames, so swiping can be checked with a screenshot.
const char* testSwipe = nullptr;
int testFrame = 0;

void runTestSwipe() {
  if (testSwipe == nullptr) return;
  testFrame++;
  constexpr int kStart = 10;  // Let the first frame settle
  constexpr int kSteps = 8;
  if (testFrame < kStart || testFrame > kStart + kSteps + 1) return;
  const int step = testFrame - kStart;
  int dx = 0, dy = 0;
  if (std::strcmp(testSwipe, "left") == 0) dx = -1;
  if (std::strcmp(testSwipe, "right") == 0) dx = 1;
  if (std::strcmp(testSwipe, "up") == 0) dy = -1;
  if (std::strcmp(testSwipe, "down") == 0) dy = 1;
  const int x = kSize / 2 - dx * 120 + dx * step * 30;
  const int y = kSize / 2 - dy * 120 + dy * step * 30;
  pushPointer(x, y, step <= kSteps);
}

void saveScreenshot(const char* path) {
  SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(
      framebuffer, kSize, kSize, 16, kSize * sizeof(lv_color_t), SDL_PIXELFORMAT_RGB565);
  if (surface != nullptr && SDL_SaveBMP(surface, path) == 0) {
    std::printf("Saved %s\n", path);
  } else {
    std::printf("Could not save %s: %s\n", path, SDL_GetError());
  }
  SDL_FreeSurface(surface);
}

// Aircraft for the radar. In the browser preview the page loads live data
// from the live-data branch and hands it over with sim_live_data() (#127).
// Between two loads the aircraft fly on along their track at their speed.
// Without live data (native simulator, or loading failed) the recording of
// real data from the fake source is played back (#13).
FakeAircraftSource fakeAircraft;
AircraftList aircraftList;
int aircraftInRange = -1;  // -1 until the first list, like on the board

bool live = false;
AircraftList liveBase;  // Live aircraft as loaded
uint32_t liveStartMs = 0;
uint32_t lastMoveMs = 0;
float liveLat = 0.0f;
float liveLon = 0.0f;
constexpr uint32_t kMoveStepMs = 1000;  // Move the aircraft once per second
constexpr float kMaxAdvanceS = 600.0f;  // Stop after 10 min without new data

// Mock location profiles and device settings for the settings screen (#58):
// three places with their own range, kept in memory only. Brightness dims the
// preview, as the backlight would on the board.
struct SimProfile {
  const char* name;
  int rangeKm;
};
SimProfile simProfiles[] = {{"Thuis", 40}, {"Werk", 20}, {"Vakantiehuis", 80}};
constexpr int kSimProfileCount = sizeof(simProfiles) / sizeof(simProfiles[0]);
int simActiveProfile = 0;
DeviceSettings simDevice;

// "Empty sky" (#82): an empty list, so the radar shows "Geen vliegtuigen in
// bereik". Chosen with the button under the preview, or SIM_NO_AIRCRAFT=1 on
// the native simulator. "Bereik vergroten" works like on the board: one step
// larger for this session, back to the profile's range when another place is
// chosen.
bool noAircraft = false;
int rangeKm = kRadarDefaultRangeKm;

// Mock type names for the detail card (#20). On the board adsb.fi sends the
// type in words ("desc"); the recording and the live adsb.lol data of the
// preview do not, so the common types get a name here.
void addMockTypeNames(AircraftList& list) {
  static const char* const kTypes[][2] = {
      {"A20N", "Airbus A-320neo"},  {"A21N", "Airbus A-321neo"}, {"A319", "Airbus A-319"},
      {"A320", "Airbus A-320"},     {"A321", "Airbus A-321"},    {"A333", "Airbus A-330-300"},
      {"A359", "Airbus A-350-900"}, {"B38M", "Boeing 737 MAX 8"}, {"B738", "Boeing 737-800"},
      {"B739", "Boeing 737-900"},   {"B77W", "Boeing 777-300ER"}, {"B789", "Boeing 787-9"},
      {"E190", "Embraer ERJ-190-100"}, {"E290", "Embraer ERJ-190-400"},
      {"E75L", "Embraer ERJ-170-200"},
  };
  for (size_t i = 0; i < list.count; i++) {
    Aircraft& a = list.items[i];
    if (a.typeName[0] != '\0') continue;
    for (const auto& t : kTypes) {
      if (std::strcmp(a.type, t[0]) == 0) {
        std::snprintf(a.typeName, sizeof(a.typeName), "%s", t[1]);
        break;
      }
    }
  }
}

// Notices on the radar (#174, #14): which data the simulated fetch delivers.
// Chosen with the "Data" buttons under the preview, or natively with
// SIM_DATA=searching|postcode|nointernet|noanswer|busy|stops.
//   Arrives     the aircraft come in after a short wait, like a fetch
//   Searching   no data ever arrives: "Vliegtuigen zoeken", after 4 s
//               "Dit duurt langer dan normaal"
//   Postcode    the same while the postcode is looked up
//   NoInternet, NoAnswer, Busy
//               every attempt fails for that reason: the radar empties,
//               "Vliegtuigen zoeken" during the first attempt, then "Geen
//               gegevens" (7g) with the real countdown of the board (retries
//               10 s, 30 s, 60 s, then every 2 min; "Te druk" 2 min)
//   Stops       the data stops coming ("Geen antwoord"): the aircraft stay,
//               turn grey after 30 s and go after 60 s, then 7g shows
enum class SimData { Arrives, Searching, Postcode, NoInternet, NoAnswer, Busy, Stops };
SimData simData = SimData::Arrives;
// A fetch on the board takes about a second. The simulator holds new data
// back this long after a new place or range, so "Vliegtuigen zoeken" shows
// like on the board (it stays at least 1 s).
constexpr uint32_t kSimFetchMs = 1500;
uint32_t dataFromMs = 0;  // No aircraft data before this time

// The simulated failing fetch: the same schedule as the board
// (aircraftfetch::Schedule), and each attempt takes kSimAttemptMs before it
// fails. "Opnieuw" asks the schedule for an attempt now, as on the board.
constexpr uint32_t kSimAttemptMs = 1500;
constexpr float kSimLat = FakeAircraftSource::kLat;
constexpr float kSimLon = FakeAircraftSource::kLon;
aircraftfetch::Schedule simSchedule;
fetchhealth::State simState = fetchhealth::State::Ok;
bool simAttempting = false;
uint32_t simAttemptStartMs = 0;
uint32_t lastDataMs = 0;  // When the aircraft on the radar arrived ("Stops")
bool simHaveList = false;

bool simFailing() {
  return simData == SimData::NoInternet || simData == SimData::NoAnswer ||
         simData == SimData::Busy || simData == SimData::Stops;
}

fetchhealth::State simFailState() {
  switch (simData) {
    case SimData::NoInternet: return fetchhealth::State::NoInternet;
    case SimData::Busy: return fetchhealth::State::RateLimited;
    default: return fetchhealth::State::Unreachable;
  }
}

// No new data for a while: grey on the radar, in the list and on the card.
void setStale(bool stale) {
  radarSetStale(stale);
  listScreenSetStale(stale);
  detailCardSetStale(stale);
}

// Empties the radar as the board does for a new place or range, and holds
// the data back for `delayMs`.
void startSearch(uint32_t delayMs) {
  const uint32_t now = nowMs();
  aircraftList.count = 0;
  aircraftList.total = 0;
  radarSetAircraft(aircraftList.items, 0);
  detailCardSetAircraft(aircraftList.items, 0, rangeKm);  // Closes the card
  radarSetHasData(false);
  listScreenClear();
  aircraftInRange = -1;
  dataFromMs = now + delayMs;
  lastMoveMs = now - kMoveStepMs;  // Show at once when the wait is over
  if (!live) fakeAircraft = FakeAircraftSource();  // Starts with a frame at once
}

// "Busy sky" (#81): kBusySkyCount made-up aircraft that keep flying through
// the 40 km range, to check that the radar stays readable when it is busy.
// Chosen with the button under the preview, or SIM_BUSY_SKY=1 on the native
// simulator.
bool busySky = false;
uint32_t busyStartMs = 0;

void showAircraft(const AircraftList& list) {
  radarSetAircraft(list.items, static_cast<int>(list.count));
  listScreenSetAircraft(list.items, static_cast<int>(list.count), rangeKm);
  static AircraftList named;
  named = list;
  addMockTypeNames(named);
  detailCardSetAircraft(named.items, static_cast<int>(named.count), rangeKm);
  radarSetHasData(true);
  aircraftInRange = radarCountAircraft(list.items, static_cast<int>(list.count), rangeKm);
}

void onRangeRequest(int nextRangeKm) {
  rangeKm = nextRangeKm;
  radarSetRange(nextRangeKm);
  startSearch(kSimFetchMs);  // Like the board: wait for the next list
}

void setNoAircraft(bool on) {
  noAircraft = on;
  if (on) busySky = false;
  rangeKm = simProfiles[simActiveProfile].rangeKm;
  radarSetRange(rangeKm);
  startSearch(kSimFetchMs);
}

void setSimData(SimData data) {
  const uint32_t now = nowMs();
  simData = data;
  busySky = false;  // The data buttons take over from "Busy sky"
  radarSetLookingUpPostcode(data == SimData::Postcode);
  // A fresh schedule, as after a successful fetch: the first attempt starts
  // at once.
  simSchedule = aircraftfetch::Schedule();
  simState = fetchhealth::State::Ok;
  simAttempting = false;
  radarSetNoData(false, "", RadarNoticeButton::None);
  listScreenSetNoData(false);
  setStale(false);
  if (data == SimData::Stops) {
    // The aircraft on the radar are the last list that came in.
    simSchedule.fetched(now, kSimLat, kSimLon, rangeKm, fetchhealth::State::Ok);
    lastDataMs = now;
    simHaveList = true;
    return;
  }
  simHaveList = false;
  startSearch(data == SimData::Arrives ? kSimFetchMs : 0);
}

void onRetry() { simSchedule.retryNow(); }

// The failing fetch of "No internet", "No answer", "Too busy" and "Data
// stops", and what the radar shows for it, with the rules of the board
// (radar_no_data_logic.h).
void updateFailingFetch(uint32_t now) {
  if (simAttempting && now - simAttemptStartMs >= kSimAttemptMs) {
    simAttempting = false;
    simState = simFailState();
    simSchedule.fetched(now, kSimLat, kSimLon, rangeKm, simState);
  }
  if (!simAttempting && simSchedule.due(now, kSimLat, kSimLon, rangeKm)) {
    simAttempting = true;
    simAttemptStartMs = now;
  }
  RadarFetchStatus fetch;
  fetch.state = simState;
  fetch.attempting = simAttempting;
  fetch.fetchingForMs = simAttempting ? now - simAttemptStartMs : 0;
  fetch.retryInMs = simSchedule.retryInMs(now);
  const RadarNoDataView view = radarNoDataView(fetch);
  radarSetNoData(view.failing, view.line, view.button);
  listScreenSetNoData(view.failing);
  if (view.failing) radarSetHasData(false);  // No "Geen vliegtuigen in bereik"
  const RadarAircraftAge age =
      radarAircraftAge(simHaveList, now - lastDataMs, aircraftfetch::kIntervalMs);
  setStale(age == RadarAircraftAge::Grey);
  if (age == RadarAircraftAge::Gone) {
    simHaveList = false;
    aircraftList.count = 0;
    aircraftList.total = 0;
    radarSetAircraft(aircraftList.items, 0);
    detailCardSetAircraft(aircraftList.items, 0, rangeKm);  // Closes the card
    listScreenClear();
    aircraftInRange = -1;
  }
}

void setBusySky() {
  if (noAircraft) setNoAircraft(false);
  live = false;
  busySky = true;
  busyStartMs = SDL_GetTicks();
  lastMoveMs = busyStartMs - kBusySkyIntervalMs;  // Show at once
}

void updateAircraft() {
  const uint32_t now = nowMs();
  if (simFailing()) {
    updateFailingFetch(now);
    return;
  }
  if (simData != SimData::Arrives || static_cast<int32_t>(now - dataFromMs) < 0) return;
  if (busySky) {
    if (now - lastMoveMs < kBusySkyIntervalMs) return;
    lastMoveMs = now;
    fakeBusySky(FakeAircraftSource::kLat, FakeAircraftSource::kLon,
                static_cast<float>(now - busyStartMs) / 1000.0f, aircraftList);
    showAircraft(aircraftList);
    return;
  }
  if (noAircraft) {
    // A new (empty) list every second, as if the fetch found nothing.
    if (now - lastMoveMs < kMoveStepMs) return;
    lastMoveMs = now;
    aircraftList.count = 0;
    aircraftList.total = 0;
    showAircraft(aircraftList);
    return;
  }
  if (live) {
    if (now - lastMoveMs < kMoveStepMs) return;
    lastMoveMs = now;
    float seconds = static_cast<float>(now - liveStartMs) / 1000.0f;
    if (seconds > kMaxAdvanceS) seconds = kMaxAdvanceS;
    aircraftList.count = liveBase.count;
    aircraftList.total = liveBase.total;
    for (size_t i = 0; i < liveBase.count; i++) {
      Aircraft& a = aircraftList.items[i];
      a = liveBase.items[i];
      aircraftAdvance(a, seconds);
      aircraftDerive(a, liveLat, liveLon);
    }
    aircraftSortByDistance(aircraftList.items, aircraftList.count);
    showAircraft(aircraftList);
    return;
  }
  if (!fakeAircraft.update(now, FakeAircraftSource::kLat, FakeAircraftSource::kLon,
                           aircraftList)) {
    return;
  }
  showAircraft(aircraftList);
}

// What the settings screen opened with, as on the board.
SettingsDraft simOpened;

const char* activeProfileName() { return simProfiles[simActiveProfile].name; }

void simSetBrightness(int percent) {
  const uint8_t v = static_cast<uint8_t>(255 * brightnessClamp(percent) / 100);
  SDL_SetTextureColorMod(texture, v, v, v);
  present();
}

void simLoadSettings(SettingsDraft& d) {
  d.profileCount = kSimProfileCount;
  d.activeProfile = simActiveProfile;
  for (int i = 0; i < kSimProfileCount; i++) {
    settingsCopyName(simProfiles[i].name, d.names[i]);
    d.rangeKm[i] = i == simActiveProfile ? rangeKm : simProfiles[i].rangeKm;
  }
  d.device = simDevice;
  simOpened = d;
}

void simSettingsDone(const SettingsDraft& result) {
  const SettingsChanges changes = settingsDiff(simOpened, result);
  for (int i = 0; i < kSimProfileCount; i++) {
    if (changes.rangeChanged[i]) simProfiles[i].rangeKm = result.rangeKm[i];
  }
  if (changes.activeChanged) simActiveProfile = result.activeProfile;
  if (changes.deviceChanged) simDevice = result.device;
  simSetBrightness(simDevice.brightness);
  // The aircraft stay those of the recording; only the range follows the
  // profile, like "Bereik vergroten" does.
  const int profileRange = simProfiles[simActiveProfile].rangeKm;
  const bool applies = changes.activeChanged || changes.rangeChanged[simActiveProfile];
  if (applies && profileRange != rangeKm) onRangeRequest(profileRange);
}

// Mock data for the clock: the local time (see localNow()), a profile name and the
// number of aircraft in range from the recording, as the board would show them.
void updateClock() {
  const tm local = localNow();
  ClockData data;
  clocklogic::setTime(data, local);
  data.profileName = activeProfileName();
  data.aircraftCount = aircraftInRange;
  data.webPin = "123456";  // Fixed fake PIN: hold the clock to see it
  clockScreenUpdate(data);
  radarSetClock(data);  // The time top right on the radar
  navSetNight(nightModeActive(simDevice.nightAuto, data.timeValid, data.hour * 60 + data.minute));
}

void setSimTime(SimTime time) {
  simTime = time;
  simTimeStartMs = nowMs();
}

// Mock weather: half cloudy, with rain coming up in the forecast.
void updateWeather() {
  WeatherScreenData data;
  data.profileName = activeProfileName();
  Weather& w = data.weather;
  w.valid = true;
  w.temperatureC = 9.2f;
  w.weatherCode = 2;
  w.windSpeedMs = 6.0f;
  w.windDirectionDeg = 225;
  w.precipitationChance = 30;
  const int codes[kWeatherForecastHours] = {2, 3, 61, 61};
  const float temperatures[kWeatherForecastHours] = {9.0f, 8.0f, 8.0f, 7.0f};
  const int chances[kWeatherForecastHours] = {30, 45, 70, 60};
  for (int i = 0; i < kWeatherForecastHours; i++) {
    w.hours[i].hour = 15 + i;
    w.hours[i].weatherCode = codes[i];
    w.hours[i].temperatureC = temperatures[i];
    w.hours[i].precipitationChance = chances[i];
  }
  weatherScreenUpdate(data);
}

// Simulated router for the status screens (#79): the real WifiManager runs
// against this driver, so the screens appear and disappear as on the board.
// In the browser the buttons under the display switch the router on and off
// (sim_router) and finish the setup (sim_setup_done). Natively the router
// answers at once, so screenshots show the radar; SIM_WIFI=on uses the
// browser timing and SIM_WIFI=off starts with the router off.
constexpr const char* kSimSsid = "Thuisnetwerk";
constexpr const char* kSimAddress = "192.168.1.50";  // Made up, also in the QR code (#202)

struct SimWifiDriver : WifiDriver {
  bool routerOn = true;
  uint32_t scanMs = 800;
  uint32_t joinMs = 1200;
  bool joining = false;
  bool connected = false;
  uint32_t scanDoneAt = 0;
  uint32_t joinedAt = 0;

  void init() override {}
  void disconnect() override { joining = connected = false; }
  void startScan() override { scanDoneAt = nowMs() + scanMs; }
  int scanComplete() override {
    if (nowMs() < scanDoneAt) return kScanRunning;
    return routerOn ? 1 : 0;
  }
  std::string scanSsid(int) override { return kSimSsid; }
  int scanRssi(int) override { return -55; }
  int scanChannel(int) override { return 6; }
  void scanDelete() override {}
  WifiJoinFailure takeJoinFailure() override { return {}; }
  std::string reasonName(int) override { return ""; }
  bool isAssociated() override { return connected; }
  void connect(const std::string&, const std::string&, int) override {
    joining = true;
    joinedAt = nowMs() + joinMs;
  }
  bool isConnected() override {
    if (!routerOn) joining = connected = false;
    if (joining && nowMs() >= joinedAt) {
      joining = false;
      connected = true;
    }
    return connected;
  }
  int rssi() override { return -55; }
  std::string localIp() override { return kSimAddress; }
  void log(const std::string& message) override { std::printf("%s\n", message.c_str()); }
};

struct SimWifiClock : WifiClock {
  uint32_t millis() override { return nowMs(); }
};

SimWifiDriver simWifiDriver;
SimWifiClock simWifiClock;
WifiManager simWifi(simWifiDriver, simWifiClock);
StatusTracker statusTracker;
bool simSetup = false;  // "Instellen" was tapped: the QR code is shown
StatusView lastStatus;  // What the status layer shows, for the capture mode

// A new version coming in over Wi-Fi (#25), started with the button under the
// preview or SIM_UPDATE=1.
constexpr uint32_t kSimUpdateMs = 12000;
bool simUpdating = false;
uint32_t simUpdateStartMs = 0;

void simStartUpdate() {
  simUpdating = true;
  simUpdateStartMs = nowMs();
}

void simRetry() {
  statusTracker.retry();
  simWifi.retryNow();
}

void simOpenSetup() { simSetup = true; }

// The user finished the setup on the phone. Wi-Fi starts again, as
// saveSetup() does on the board.
void simFinishSetup() {
  if (!simSetup) return;
  simSetup = false;
  simWifi.begin();
}

void startWifi() {
  simWifi.setNetworks({{kSimSsid, "geheim"}});
  simWifi.begin();
  statusScreenOnRetry(simRetry);
  statusScreenOnSetup(simOpenSetup);
}

void updateStatus() {
  if (!simSetup) simWifi.update();
  StatusInput in;
  in.setupActive = simSetup;
  in.wifi = simWifi.status();
  profileQrSetAddress(simWifi.isConnected() ? kSimAddress : "");
  const tm local = localNow();
  in.minuteOfDay = local.tm_hour * 60 + local.tm_min;
  lastStatus = statusTracker.update(in, nowMs());
  if (simUpdating) {
    // On the board the screen goes away because it restarts.
    const uint32_t ms = nowMs() - simUpdateStartMs;
    lastStatus.kind = ms < kSimUpdateMs + 1500 ? StatusKind::Updating : StatusKind::None;
    lastStatus.percent = ms < kSimUpdateMs ? static_cast<int>(ms * 100 / kSimUpdateMs) : 100;
    if (lastStatus.kind == StatusKind::None) simUpdating = false;
  }
  // Fixed fake password: on the board it is random for every start.
  statusScreenUpdate(lastStatus, "Radar-1A2B", "kmpxrqht", "4.3.2.1");
}

// Capture mode for the release notes (native only): SIM_CAPTURE=dir plays
// the script below on the virtual clock and saves every screen as
// dir/<name>.bmp and every clip as dir/<name>-000.bmp, -001.bmp, ... (one
// frame every kClipFrameMs). tools/release_media.py turns them into PNG
// files and GIFs. The aircraft come from the recording, the time is fixed,
// so the pictures only change when the UI changes.
enum class CaptureOp { Do, Wait, WaitFor, Shot, ClipBegin, ClipEnd };

struct CaptureStep {
  CaptureOp op;
  void (*action)();      // Do
  bool (*condition)();   // WaitFor
  uint32_t ms;           // Wait: duration. WaitFor: time limit
  const char* name;      // Shot, ClipBegin
};

constexpr uint32_t kClipFrameMs = 80;  // 12.5 frames per second

CaptureStep doStep(void (*action)()) { return {CaptureOp::Do, action, nullptr, 0, nullptr}; }
CaptureStep waitStep(uint32_t ms) { return {CaptureOp::Wait, nullptr, nullptr, ms, nullptr}; }
CaptureStep waitForStep(bool (*condition)(), uint32_t limitMs) {
  return {CaptureOp::WaitFor, nullptr, condition, limitMs, nullptr};
}
CaptureStep shotStep(const char* name) { return {CaptureOp::Shot, nullptr, nullptr, 0, name}; }
CaptureStep clipBeginStep(const char* name) {
  return {CaptureOp::ClipBegin, nullptr, nullptr, 0, name};
}
CaptureStep clipEndStep() { return {CaptureOp::ClipEnd, nullptr, nullptr, 0, nullptr}; }

// The router goes away. The scan and join take as long as in the browser
// preview, so "Verbinden met wifi" stays on screen for a moment.
void captureRouterOff() {
  simWifiDriver.routerOn = false;
  simWifiDriver.scanMs = 800;
  simWifiDriver.joinMs = 1200;
}

void captureRouterOn() {
  simWifiDriver.routerOn = true;
  simRetry();
}

bool statusNone() { return lastStatus.kind == StatusKind::None; }
bool statusConnecting() { return lastStatus.kind == StatusKind::Connecting; }
// "Geen wifi" while it waits a few seconds for the next attempt, so the
// screen shows the countdown and not "Bezig met een nieuwe poging".
bool statusNoWifiWaiting() {
  return lastStatus.kind == StatusKind::NoWifi && !lastStatus.retrying &&
         lastStatus.retryInMs >= 3000;
}

const CaptureStep kCaptureScript[] = {
    // Radar with the recorded aircraft, then one full turn of the sweep.
    waitStep(1500),
    shotStep("radar"),
    clipBeginStep("radar-sweep"),
    waitStep(sweepPeriodMs(false)),
    clipEndStep(),

    // Through the pages: radar, clock, weather and back.
    clipBeginStep("swipe"),
    waitStep(600),
    doStep([] { navGoTo(Screen::Clock); }),
    waitStep(1400),
    doStep([] { navGoTo(Screen::Weather); }),
    waitStep(1400),
    doStep([] { navGoTo(Screen::Clock); }),
    waitStep(700),
    doStep([] { navGoTo(Screen::Radar); }),
    waitStep(1000),
    clipEndStep(),

    doStep([] { navGoTo(Screen::Clock); }),
    waitStep(1000),
    shotStep("clock"),
    doStep([] { navGoTo(Screen::Weather); }),
    waitStep(1000),
    shotStep("weather"),
    doStep([] { navGoTo(Screen::Radar); }),
    waitStep(1000),
    doStep([] { navGoTo(Screen::List); }),
    waitStep(1000),
    shotStep("list"),
    doStep([] { navGoTo(Screen::Radar); }),
    waitStep(1000),

    // Empty sky: "Geen vliegtuigen in bereik". "Vliegtuigen zoeken" shows
    // first (kSimFetchMs, and at least 1 s), so wait until it is gone.
    doStep([] { setNoAircraft(true); }),
    waitStep(3000),
    shotStep("no-aircraft"),
    doStep([] { setNoAircraft(false); }),
    waitStep(1500),

    // Wi-Fi gone: "Opnieuw" starts counting again, so "Verbinden met wifi"
    // shows at once (no grace time), and after three attempts "Geen wifi".
    doStep(captureRouterOff),
    waitStep(200),
    doStep(simRetry),
    waitForStep(statusConnecting, 5000),
    waitStep(400),
    shotStep("wifi-connecting"),
    waitForStep(statusNoWifiWaiting, 120000),
    waitStep(400),
    shotStep("wifi-none"),
    doStep(captureRouterOn),
    waitForStep(statusNone, 10000),
    waitStep(1000),

    // Setup with the QR code, then back to the radar.
    doStep(simOpenSetup),
    waitStep(1000),
    shotStep("setup"),
    doStep(simFinishSetup),
    waitForStep(statusNone, 10000),
};
constexpr size_t kCaptureSteps = sizeof(kCaptureScript) / sizeof(kCaptureScript[0]);

const char* captureDir = nullptr;
size_t captureStep = 0;
bool captureStepStarted = false;
uint32_t captureStepStartMs = 0;
const char* clipName = nullptr;
int clipFrame = 0;
uint32_t clipNextMs = 0;

void saveCapture(const char* name, int frame) {
  char path[512];
  if (frame < 0) {
    std::snprintf(path, sizeof(path), "%s/%s.bmp", captureDir, name);
  } else {
    std::snprintf(path, sizeof(path), "%s/%s-%03d.bmp", captureDir, name, frame);
  }
  lv_refr_now(nullptr);  // Draw everything that is pending first
  saveScreenshot(path);
}

void saveClipFrame() {
  saveCapture(clipName, clipFrame++);
  clipNextMs += kClipFrameMs;
}

void runCapture() {
  if (captureDir == nullptr) return;
  if (clipName != nullptr && virtualMs >= clipNextMs) saveClipFrame();
  while (captureStep < kCaptureSteps) {
    const CaptureStep& step = kCaptureScript[captureStep];
    if (!captureStepStarted) {
      captureStepStarted = true;
      captureStepStartMs = virtualMs;
    }
    const uint32_t elapsed = virtualMs - captureStepStartMs;
    switch (step.op) {
      case CaptureOp::Do: step.action(); break;
      case CaptureOp::Wait:
        if (elapsed < step.ms) return;
        break;
      case CaptureOp::WaitFor:
        if (!step.condition()) {
          if (elapsed < step.ms) return;
          std::printf("Capture: step %u timed out, going on\n", static_cast<unsigned>(captureStep));
        }
        break;
      case CaptureOp::Shot: saveCapture(step.name, -1); break;
      case CaptureOp::ClipBegin:
        clipName = step.name;
        clipFrame = 0;
        clipNextMs = virtualMs;
        saveClipFrame();
        break;
      case CaptureOp::ClipEnd:
        std::printf("Capture: clip %s has %d frames\n", clipName, clipFrame);
        clipName = nullptr;
        break;
    }
    captureStep++;
    captureStepStarted = false;
  }
  std::printf("Capture done\n");
  running = false;
}

void loopOnce() {
  if (virtualTime) virtualMs += kCaptureStepMs;
  handleEvents();
  updateAircraft();
  updateClock();
  updateWeather();
  updateStatus();
  runTestSwipe();
  lv_timer_handler();
  runCapture();
  if (screenshotPath != nullptr && --framesLeft <= 0) {
    saveScreenshot(screenshotPath);
    running = false;
  }
#ifdef __EMSCRIPTEN__
  if (!running) emscripten_cancel_main_loop();
#endif
}

}  // namespace

extern "C" uint32_t sim_tick_ms(void) { return nowMs(); }

#ifdef __EMSCRIPTEN__
// Called by shell.html with the text of a live-data file (adsb.lol answer),
// the location it was fetched for and how old the file is in seconds. Returns
// 1 when it could be read; then the radar shows these aircraft around that
// location, already moved on by the age of the file (at most kMaxAdvanceS).
// Returns 0 otherwise, and the radar keeps what it showed.
extern "C" EMSCRIPTEN_KEEPALIVE int sim_live_data(const char* json, int length, float lat,
                                                  float lon, float ageSeconds) {
  static AircraftList parsed;
  if (json == nullptr || length <= 0 ||
      aircraftparser::parse(json, static_cast<size_t>(length), lat, lon, parsed) !=
          aircraftparser::Result::Ok) {
    return 0;
  }
  // Another place: the radar empties and searches, as on the board.
  const bool samePlace = live && std::fabs(lat - liveLat) <= 0.01f && std::fabs(lon - liveLon) <= 0.01f;
  liveBase.count = parsed.count;
  liveBase.total = parsed.total;
  for (size_t i = 0; i < parsed.count; i++) liveBase.items[i] = parsed.items[i];
  liveLat = lat;
  liveLon = lon;
  live = true;
  busySky = false;
  if (noAircraft) {
    setNoAircraft(false);
  } else if (!samePlace) {
    startSearch(kSimFetchMs);
  }
  // The positions are from the moment the file was fetched: start the clock
  // there, so a file of a few minutes old does not show aircraft that far
  // behind. The cap in updateAircraft() limits the drift for very old files.
  float age = ageSeconds > 0.0f ? ageSeconds : 0.0f;
  if (age > kMaxAdvanceS) age = kMaxAdvanceS;
  const uint32_t now = nowMs();
  liveStartMs = now - static_cast<uint32_t>(age * 1000.0f);
  lastMoveMs = now - kMoveStepMs;  // Show at once
  return 1;
}

// Called by shell.html: switches the simulated Wi-Fi router on (1) or off (0).
extern "C" EMSCRIPTEN_KEEPALIVE void sim_router(int on) { simWifiDriver.routerOn = on != 0; }

// Called by shell.html: the user finished the setup on the phone. Wi-Fi
// starts again, as saveSetup() does on the board.
extern "C" EMSCRIPTEN_KEEPALIVE void sim_setup_done() { simFinishSetup(); }

// Called by shell.html: a new version comes in over Wi-Fi (#25).
extern "C" EMSCRIPTEN_KEEPALIVE void sim_update() { simStartUpdate(); }

// Called by shell.html when live data cannot be loaded: back to the recording.
extern "C" EMSCRIPTEN_KEEPALIVE void sim_use_recording() {
  if (noAircraft) setNoAircraft(false);
  if (busySky) {
    busySky = false;
    fakeAircraft = FakeAircraftSource();  // Starts again, shows a frame at once
  }
  if (!live) return;
  live = false;
  fakeAircraft = FakeAircraftSource();  // Starts again, shows a frame at once
}

// Called by shell.html for the "Location estimated" buttons (#71): on (1)
// plays a profile whose postcode was not found, so the location comes from
// the IP address; off (0) goes back to the postcode location.
extern "C" EMSCRIPTEN_KEEPALIVE void sim_location_estimated(int on) {
  radarSetLocationEstimated(on != 0, "Postcode niet gevonden");
}

// Called by shell.html for the "Empty sky" button: no aircraft at all, so the
// radar shows "Geen vliegtuigen in bereik" (#82).
extern "C" EMSCRIPTEN_KEEPALIVE void sim_no_aircraft() { setNoAircraft(true); }

// Called by shell.html for the "Data" buttons (#174, #14): 0 the data
// arrives, 1 it never arrives, 2 the same while the postcode is looked up,
// 3 no internet, 4 no answer, 5 too busy (429), 6 the data stops coming.
extern "C" EMSCRIPTEN_KEEPALIVE void sim_data(int mode) {
  setSimData(mode == 1   ? SimData::Searching
             : mode == 2 ? SimData::Postcode
             : mode == 3 ? SimData::NoInternet
             : mode == 4 ? SimData::NoAnswer
             : mode == 5 ? SimData::Busy
             : mode == 6 ? SimData::Stops
                         : SimData::Arrives);
}

// Called by shell.html for the "Time" buttons (#23): 0 the time of this
// computer, 1 an afternoon, 2 a night. Night mode follows from it by the same
// rule as on the board, and only when it is on in the settings.
extern "C" EMSCRIPTEN_KEEPALIVE void sim_time(int mode) {
  setSimTime(mode == 1 ? SimTime::Day : mode == 2 ? SimTime::Night : SimTime::Real);
}

// Called by shell.html for the "Busy sky" button: kBusySkyCount aircraft in
// range, to check that the radar stays readable (#81).
extern "C" EMSCRIPTEN_KEEPALIVE void sim_busy_sky() { setBusySky(); }
#endif

int main(int, char**) {
#ifndef __EMSCRIPTEN__
  // Capture mode: decided before anything reads the clock.
  captureDir = std::getenv("SIM_CAPTURE");
  virtualTime = captureDir != nullptr;
#endif
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    std::printf("SDL_Init failed: %s\n", SDL_GetError());
    return 1;
  }
  window = SDL_CreateWindow("Flight Radar simulator", SDL_WINDOWPOS_CENTERED,
                            SDL_WINDOWPOS_CENTERED, kSize, kSize, 0);
  renderer = SDL_CreateRenderer(window, -1, 0);
  texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
                              SDL_TEXTUREACCESS_STREAMING, kSize, kSize);
  if (window == nullptr || renderer == nullptr || texture == nullptr) {
    std::printf("SDL setup failed: %s\n", SDL_GetError());
    return 1;
  }

  lv_init();

  static lv_disp_draw_buf_t drawBuf;
  lv_disp_draw_buf_init(&drawBuf, drawBuffer, nullptr, kSize * 60);
  static lv_disp_drv_t dispDrv;
  lv_disp_drv_init(&dispDrv);
  dispDrv.hor_res = kSize;
  dispDrv.ver_res = kSize;
  dispDrv.flush_cb = flush;
  dispDrv.draw_buf = &drawBuf;
  lv_disp_drv_register(&dispDrv);

  static lv_indev_drv_t indevDrv;
  lv_indev_drv_init(&indevDrv);
  indevDrv.type = LV_INDEV_TYPE_POINTER;
  indevDrv.read_cb = readPointer;
  ui::applyTouchFeel(&indevDrv);  // Same glide as the board.
  lv_indev_drv_register(&indevDrv);

  // Same UI as the firmware.
  navInit();
  radarOnRangeRequest(onRangeRequest);
  versionPageSet("v0.2.0", "Dec 24 2026");  // Fixed, so pictures stay the same
  settingsScreenOnLoad(simLoadSettings);
  settingsScreenOnDone(simSettingsDone);
  settingsScreenOnBrightness(simSetBrightness);
  radarOnRetry(onRetry);
#ifndef __EMSCRIPTEN__
  const char* wifiEnv = std::getenv("SIM_WIFI");
  if (wifiEnv == nullptr) simWifiDriver.scanMs = simWifiDriver.joinMs = 0;
  if (wifiEnv != nullptr && std::strcmp(wifiEnv, "off") == 0) simWifiDriver.routerOn = false;
#endif
  startWifi();

#ifdef __EMSCRIPTEN__
  // The preview opens with "Vliegtuigen zoeken", as the board does after
  // connecting: the first aircraft come in after a short wait.
  dataFromMs = 2000;
  emscripten_set_main_loop(loopOnce, 0, 1);
#else
  if (captureDir == nullptr) screenshotPath = std::getenv("SIM_SCREENSHOT");
  testSwipe = std::getenv("SIM_SWIPE");
  if (std::getenv("SIM_NO_AIRCRAFT") != nullptr) setNoAircraft(true);
  if (std::getenv("SIM_BUSY_SKY") != nullptr) setBusySky();
  if (std::getenv("SIM_LOCATION_ESTIMATED") != nullptr) {
    radarSetLocationEstimated(true, "Postcode niet gevonden");
  }
  if (std::getenv("SIM_UPDATE") != nullptr) simStartUpdate();
  if (std::getenv("SIM_NIGHT") != nullptr) setSimTime(SimTime::Night);
  if (const char* data = std::getenv("SIM_DATA")) {
    if (std::strcmp(data, "searching") == 0) setSimData(SimData::Searching);
    if (std::strcmp(data, "postcode") == 0) setSimData(SimData::Postcode);
    if (std::strcmp(data, "nointernet") == 0) setSimData(SimData::NoInternet);
    if (std::strcmp(data, "noanswer") == 0) setSimData(SimData::NoAnswer);
    if (std::strcmp(data, "busy") == 0) setSimData(SimData::Busy);
    if (std::strcmp(data, "stops") == 0) setSimData(SimData::Stops);
  }
  if (std::getenv("SIM_PROFILE_QR") != nullptr) {
    navGoTo(Screen::Settings);
    profileQrOpen();
  }
  if (std::getenv("SIM_VERSION") != nullptr) {
    navGoTo(Screen::Settings);
    versionPageOpen();
  }
  const char* frames = std::getenv("SIM_FRAMES");
  framesLeft = frames != nullptr ? std::atoi(frames) : 60;
  while (running) {
    loopOnce();
    if (!virtualTime) SDL_Delay(5);
  }
  SDL_Quit();
#endif
  return 0;
}
