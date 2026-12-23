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
#include "data/fake_aircraft_source.h"
#include "data/wifi_manager.h"
#include "sim_tick.h"
#include "ui/clock_screen.h"
#include "ui/list_screen.h"
#include "ui/navigation.h"
#include "ui/radar_no_data_logic.h"
#include "ui/radar_screen.h"
#include "ui/status_screen.h"
#include "ui/theme.h"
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

void saveScreenshot() {
  SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(
      framebuffer, kSize, kSize, 16, kSize * sizeof(lv_color_t), SDL_PIXELFORMAT_RGB565);
  if (surface != nullptr && SDL_SaveBMP(surface, screenshotPath) == 0) {
    std::printf("Saved %s\n", screenshotPath);
  } else {
    std::printf("Could not save %s: %s\n", screenshotPath, SDL_GetError());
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

// "Empty sky" (#82): an empty list, so the radar shows "Geen vliegtuigen in
// bereik". Chosen with the button under the preview, or SIM_NO_AIRCRAFT=1 on
// the native simulator. "Bereik vergroten" works like on the board: one step
// larger for this session, back to 40 km when another place is chosen.
bool noAircraft = false;
int rangeKm = kRadarDefaultRangeKm;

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
// like on the board (it appears after 0.8 s and stays at least 1 s).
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

// Empties the radar as the board does for a new place or range, and holds
// the data back for `delayMs`.
void startSearch(uint32_t delayMs) {
  const uint32_t now = SDL_GetTicks();
  aircraftList.count = 0;
  aircraftList.total = 0;
  radarSetAircraft(aircraftList.items, 0);
  radarSetHasData(false);
  listScreenClear();
  aircraftInRange = -1;
  dataFromMs = now + delayMs;
  lastMoveMs = now - kMoveStepMs;  // Show at once when the wait is over
  if (!live) fakeAircraft = FakeAircraftSource();  // Starts with a frame at once
}

void showAircraft(const AircraftList& list) {
  radarSetAircraft(list.items, static_cast<int>(list.count));
  listScreenSetAircraft(list.items, static_cast<int>(list.count), rangeKm);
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
  rangeKm = kRadarDefaultRangeKm;
  radarSetRange(rangeKm);
  startSearch(kSimFetchMs);
}

void setSimData(SimData data) {
  const uint32_t now = SDL_GetTicks();
  simData = data;
  radarSetLookingUpPostcode(data == SimData::Postcode);
  // A fresh schedule, as after a successful fetch: the first attempt starts
  // at once.
  simSchedule = aircraftfetch::Schedule();
  simState = fetchhealth::State::Ok;
  simAttempting = false;
  radarSetNoData(false, "", RadarNoticeButton::None);
  radarSetStale(false);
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
  if (view.failing) radarSetHasData(false);  // No "Geen vliegtuigen in bereik"
  const RadarAircraftAge age =
      radarAircraftAge(simHaveList, now - lastDataMs, aircraftfetch::kIntervalMs);
  radarSetStale(age == RadarAircraftAge::Grey);
  if (age == RadarAircraftAge::Gone) {
    simHaveList = false;
    aircraftList.count = 0;
    aircraftList.total = 0;
    radarSetAircraft(aircraftList.items, 0);
    listScreenClear();
    aircraftInRange = -1;
  }
}

void updateAircraft() {
  const uint32_t now = SDL_GetTicks();
  if (simFailing()) {
    updateFailingFetch(now);
    return;
  }
  if (simData != SimData::Arrives || static_cast<int32_t>(now - dataFromMs) < 0) return;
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

// Mock data for the clock: the PC's local time, a profile name and the
// number of aircraft in range from the recording, as the board would show them.
void updateClock() {
  const time_t now = std::time(nullptr);
  tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  ClockData data;
  clocklogic::setTime(data, local);
  data.profileName = "Thuis";
  data.aircraftCount = aircraftInRange;
  clockScreenUpdate(data);
  radarSetClock(data);  // The time top right on the radar
}

// Mock weather: half cloudy, with rain coming up in the forecast.
void updateWeather() {
  WeatherScreenData data;
  data.profileName = "Thuis";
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
  void startScan() override { scanDoneAt = SDL_GetTicks() + scanMs; }
  int scanComplete() override {
    if (SDL_GetTicks() < scanDoneAt) return kScanRunning;
    return routerOn ? 1 : 0;
  }
  std::string scanSsid(int) override { return kSimSsid; }
  int scanRssi(int) override { return -55; }
  void scanDelete() override {}
  void connect(const std::string&, const std::string&) override {
    joining = true;
    joinedAt = SDL_GetTicks() + joinMs;
  }
  bool isConnected() override {
    if (!routerOn) joining = connected = false;
    if (joining && SDL_GetTicks() >= joinedAt) {
      joining = false;
      connected = true;
    }
    return connected;
  }
  int rssi() override { return -55; }
  std::string localIp() override { return "192.168.1.50"; }
  void log(const std::string& message) override { std::printf("%s\n", message.c_str()); }
};

struct SimWifiClock : WifiClock {
  uint32_t millis() override { return SDL_GetTicks(); }
};

SimWifiDriver simWifiDriver;
SimWifiClock simWifiClock;
WifiManager simWifi(simWifiDriver, simWifiClock);
StatusTracker statusTracker;
bool simSetup = false;  // "Instellen" was tapped: the QR code is shown

void simRetry() {
  statusTracker.retry();
  simWifi.retryNow();
}

void simOpenSetup() { simSetup = true; }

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
  const time_t now = std::time(nullptr);
  tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  in.minuteOfDay = local.tm_hour * 60 + local.tm_min;
  // Fixed fake password: on the board it is random for every start.
  statusScreenUpdate(statusTracker.update(in, SDL_GetTicks()), "Radar-1A2B", "kmpxrqht",
                     "4.3.2.1");
}

void loopOnce() {
  handleEvents();
  updateAircraft();
  updateClock();
  updateWeather();
  updateStatus();
  runTestSwipe();
  lv_timer_handler();
  if (screenshotPath != nullptr && --framesLeft <= 0) {
    saveScreenshot();
    running = false;
  }
#ifdef __EMSCRIPTEN__
  if (!running) emscripten_cancel_main_loop();
#endif
}

}  // namespace

extern "C" uint32_t sim_tick_ms(void) { return SDL_GetTicks(); }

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
  const uint32_t now = SDL_GetTicks();
  liveStartMs = now - static_cast<uint32_t>(age * 1000.0f);
  lastMoveMs = now - kMoveStepMs;  // Show at once
  return 1;
}

// Called by shell.html: switches the simulated Wi-Fi router on (1) or off (0).
extern "C" EMSCRIPTEN_KEEPALIVE void sim_router(int on) { simWifiDriver.routerOn = on != 0; }

// Called by shell.html: the user finished the setup on the phone. Wi-Fi
// starts again, as saveSetup() does on the board.
extern "C" EMSCRIPTEN_KEEPALIVE void sim_setup_done() {
  if (!simSetup) return;
  simSetup = false;
  simWifi.begin();
}

// Called by shell.html when live data cannot be loaded: back to the recording.
extern "C" EMSCRIPTEN_KEEPALIVE void sim_use_recording() {
  if (noAircraft) setNoAircraft(false);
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

// Called by shell.html for the "Day" and "Night" buttons: the radar in day
// or night colors.
extern "C" EMSCRIPTEN_KEEPALIVE void sim_night(int on) {
  radarSetLabelMode(on != 0 ? RadarLabelMode::Night : RadarLabelMode::Day);
}
#endif

int main(int, char**) {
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
  lv_indev_drv_register(&indevDrv);

  // Same UI as the firmware.
  navInit();
  radarOnRangeRequest(onRangeRequest);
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
  screenshotPath = std::getenv("SIM_SCREENSHOT");
  testSwipe = std::getenv("SIM_SWIPE");
  if (std::getenv("SIM_NO_AIRCRAFT") != nullptr) setNoAircraft(true);
  if (std::getenv("SIM_LOCATION_ESTIMATED") != nullptr) {
    radarSetLocationEstimated(true, "Postcode niet gevonden");
  }
  if (std::getenv("SIM_NIGHT") != nullptr) radarSetLabelMode(RadarLabelMode::Night);
  if (const char* data = std::getenv("SIM_DATA")) {
    if (std::strcmp(data, "searching") == 0) setSimData(SimData::Searching);
    if (std::strcmp(data, "postcode") == 0) setSimData(SimData::Postcode);
    if (std::strcmp(data, "nointernet") == 0) setSimData(SimData::NoInternet);
    if (std::strcmp(data, "noanswer") == 0) setSimData(SimData::NoAnswer);
    if (std::strcmp(data, "busy") == 0) setSimData(SimData::Busy);
    if (std::strcmp(data, "stops") == 0) setSimData(SimData::Stops);
  }
  const char* frames = std::getenv("SIM_FRAMES");
  framesLeft = frames != nullptr ? std::atoi(frames) : 60;
  while (running) {
    loopOnce();
    SDL_Delay(5);
  }
  SDL_Quit();
#endif
  return 0;
}
