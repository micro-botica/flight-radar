// Flight Radar simulator: runs the firmware UI from firmware/src/ui on a PC
// or in the browser (Emscripten), with SDL2 for the window and the mouse.
//
// Only code that does not depend on Arduino can run here. Screens get their
// data through plain structs, so the simulator can feed them mock data.

#include <SDL.h>
#include <lvgl.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "sim_tick.h"
#include "ui/clock_screen.h"
#include "ui/navigation.h"
#include "data/fake_aircraft_source.h"
#include "ui/radar_screen.h"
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

// Aircraft from the fake source: a recording of real adsb.lol data around
// Zaandam, a new frame every 10 s (issue #13). Live data follows in #127.
FakeAircraftSource fakeAircraft;
AircraftList aircraftList;
int aircraftInRange = -1;  // -1 until the first frame, like on the board

void updateAircraft() {
  if (!fakeAircraft.update(SDL_GetTicks(), FakeAircraftSource::kLat, FakeAircraftSource::kLon,
                           aircraftList)) {
    return;
  }
  radarSetAircraft(aircraftList.items, static_cast<int>(aircraftList.count));
  aircraftInRange = 0;
  for (size_t i = 0; i < aircraftList.count; i++) {
    const Aircraft& a = aircraftList.items[i];
    if (a.hasPosition && a.distanceKm <= static_cast<float>(kRadarDefaultRangeKm)) {
      aircraftInRange++;
    }
  }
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

void loopOnce() {
  handleEvents();
  updateAircraft();
  updateClock();
  updateWeather();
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

#ifdef __EMSCRIPTEN__
  emscripten_set_main_loop(loopOnce, 0, 1);
#else
  screenshotPath = std::getenv("SIM_SCREENSHOT");
  testSwipe = std::getenv("SIM_SWIPE");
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
