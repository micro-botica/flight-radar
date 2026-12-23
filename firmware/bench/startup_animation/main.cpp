// Test program for the startup animation (issue #148), apart from the real
// firmware. It plays the heaviest part of "Thuiskomen" and the sweep of
// "Gevonden" in several ways, measures every frame and prints a report:
//   pio run -d firmware -e bench_startup -t upload
//   pio device monitor -d firmware -e bench_startup
// Back to the real firmware: pio run -d firmware -t upload. Settings stay.

#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <lvgl.h>
#include <soc/esp32s3/rtc.h>

#include "../../src/ui/display.h"
#include "scene.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef WIFI_SSID  // No network filled in: test 6 only scans
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#endif

LV_FONT_DECLARE(font_space_grotesk_600_26);
LV_FONT_DECLARE(font_inter_600_18);

namespace {

constexpr float kStep = 1.0f / 12;  // The design uses 12 pictures a second
constexpr uint32_t kStepUs = 83333;
constexpr int kRounds = 2;

enum class Extra { None, FastBuffer, WifiConnect, SaveProfiles };

struct Pass {
  const char* name;    // In the report
  const char* screen;  // On the display, Dutch
  Method method;
  Extra extra;
};
const Pass kPasses[] = {
    {"1 ready-made images", "Vaste plaatjes", Method::Canvas, Extra::None},
    {"2 turned live", "Live gedraaid", Method::LiveTurn, Extra::None},
    {"3 lv_arc objects", "LVGL-boogjes", Method::ArcObjects, Extra::None},
    {"4 sweep, 4 lines", "Sweep van Gevonden", Method::Sweep, Extra::None},
    {"5 as 1, fast memory", "Snel geheugen", Method::Canvas, Extra::FastBuffer},
    {"6 as 1, with Wi-Fi", "Met wifi", Method::Canvas, Extra::WifiConnect},
    {"7 as 1, with saving", "Met opslaan", Method::Canvas, Extra::SaveProfiles},
};
constexpr int kPassCount = sizeof(kPasses) / sizeof(kPasses[0]);

struct Result {
  uint32_t frames = 0;
  uint32_t late = 0;       // Frames over 83 ms
  uint32_t longestUs = 0;  // Longest frame
  float longestAt = 0;     // Where in the animation that was
  uint64_t playUs = 0;     // Total playing time
  uint64_t sceneUs = 0;    // Moving things and drawing in the background
  uint64_t renderUs = 0;   // LVGL
  uint64_t copyUs = 0;     // To the picture memory of the panel
  uint64_t pixels = 0;
};
// [pass][0]: fixed steps of 1/12 s, the same work on every board.
// [pass][1]: as many frames as the board can make.
Result results[kPassCount][2];

lv_color_t* sceneBuffer = nullptr;
uint8_t* spriteBuffer = nullptr;
String notes;  // Extra lines for the report

uint64_t copyUs = 0;
uint64_t copiedPixels = 0;
void (*panelFlush)(lv_disp_drv_t*, const lv_area_t*, lv_color_t*) = nullptr;

void timedFlush(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* pixels) {
  copiedPixels += static_cast<uint32_t>(lv_area_get_width(area)) * lv_area_get_height(area);
  const int64_t start = esp_timer_get_time();
  panelFlush(drv, area, pixels);
  copyUs += esp_timer_get_time() - start;
}

// Goes into the report. During a measurement nothing is sent over serial,
// because that can wait for the computer and would count as a slow frame.
bool measuring = false;

void note(const char* format, ...) {
  char line[160];
  va_list args;
  va_start(args, format);
  vsnprintf(line, sizeof(line), format, args);
  va_end(args);
  notes += line;
  notes += '\n';
  if (!measuring) Serial.println(line);
}

void showText(const char* title, const char* text) {
  lv_obj_t* screen = lv_scr_act();
  lv_obj_clean(screen);
  lv_obj_set_style_bg_color(screen, lv_color_hex(0x0A0E13), 0);
  lv_obj_t* a = lv_label_create(screen);
  lv_label_set_text(a, title);
  lv_obj_set_style_text_font(a, &font_space_grotesk_600_26, 0);
  lv_obj_set_style_text_color(a, lv_color_hex(0xFFFFFF), 0);
  lv_obj_align(a, LV_ALIGN_CENTER, 0, -18);
  lv_obj_t* b = lv_label_create(screen);
  lv_label_set_text(b, text);
  lv_obj_set_style_text_font(b, &font_inter_600_18, 0);
  lv_obj_set_style_text_color(b, lv_color_hex(0xC9D3DE), 0);
  lv_obj_align(b, LV_ALIGN_CENTER, 0, 18);
  lv_refr_now(nullptr);
}

// ----------------------------------------------------------------- extras ----

// The same writes as ProfileStore::save() with two profiles, which the
// firmware does each time it connects. In its own namespace.
uint32_t saveLikeProfiles() {
  const int64_t start = esp_timer_get_time();
  Preferences prefs;
  prefs.begin("bench", false);
  prefs.clear();
  prefs.putUChar("count", 2);
  prefs.putChar("active", 0);
  for (int i = 0; i < 2; i++) {
    const String n(i);
    prefs.putString(("n" + n).c_str(), "Voorbeeld");
    prefs.putString(("s" + n).c_str(), "network-name");
    prefs.putString(("w" + n).c_str(), "network-password");
    prefs.putString(("z" + n).c_str(), "1234AB");
    prefs.putFloat(("la" + n).c_str(), 1.0f);
    prefs.putFloat(("lo" + n).c_str(), 2.0f);
    prefs.putUChar(("r" + n).c_str(), 40);
  }
  prefs.end();
  return esp_timer_get_time() - start;
}

// Scan first, then connect, both in the background like the firmware does.
struct WifiRun {
  bool connecting = false;
  bool connected = false;
};
WifiRun wifiRun;

void wifiStart() {
  wifiRun = {};
  WiFi.persistent(false);  // Do not touch the saved network
  const int64_t start = esp_timer_get_time();
  WiFi.mode(WIFI_STA);
  WiFi.scanNetworks(true);
  note("Wi-Fi start before the animation: %lu ms",
       static_cast<unsigned long>((esp_timer_get_time() - start) / 1000));
}

void wifiPoll(float t) {
  if (!wifiRun.connecting && WiFi.scanComplete() >= 0) {
    note("Wi-Fi: scan ready at %.2f s, connecting", t);
    WiFi.scanDelete();
    if (WIFI_SSID[0] != 0) WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    wifiRun.connecting = true;
  }
  if (wifiRun.connecting && !wifiRun.connected && WiFi.status() == WL_CONNECTED) {
    note("Wi-Fi: connected at %.2f s", t);
    wifiRun.connected = true;
  }
}

void wifiStop() {
  if (!wifiRun.connected) note("Wi-Fi: not connected before the end");
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  delay(300);
}

// ---------------------------------------------------------------- playing ----

void play(const Pass& pass, bool fixedSteps, Result& r) {
  const bool sweep = pass.method == Method::Sweep;
  const float start = sweep ? 4 * kStep : 5 * kStep;
  const float end = sweep ? kSweepEnd : kSceneEnd;
  bool saved = false;

  sceneBegin(pass.method, false, sceneBuffer, spriteBuffer);
  sceneFrame(start);
  lv_refr_now(nullptr);  // The first picture is not measured
  if (pass.extra == Extra::WifiConnect) wifiStart();

  measuring = true;
  const int64_t begin = esp_timer_get_time();
  for (int i = 1;; i++) {
    if (fixedSteps) {
      while (esp_timer_get_time() - begin < static_cast<int64_t>(i) * kStepUs) delay(1);
    }
    const int64_t frameStart = esp_timer_get_time();
    const float t = start + 0.0005f + (fixedSteps ? i * kStep : (frameStart - begin) / 1e6f);
    if (t > end) break;

    copyUs = copiedPixels = 0;
    if (pass.extra == Extra::WifiConnect) wifiPoll(t);
    if (pass.extra == Extra::SaveProfiles && !saved && t > 1.5f) {
      note("Saving took %lu ms", static_cast<unsigned long>(saveLikeProfiles() / 1000));
      saved = true;
    }
    sceneFrame(t);
    const int64_t drawn = esp_timer_get_time();
    lv_refr_now(nullptr);
    const int64_t done = esp_timer_get_time();

    const uint32_t took = done - frameStart;
    r.frames++;
    r.sceneUs += drawn - frameStart;
    r.renderUs += done - drawn - copyUs;
    r.copyUs += copyUs;
    r.pixels += copiedPixels;
    if (took > kStepUs) r.late++;
    if (took > r.longestUs) {
      r.longestUs = took;
      r.longestAt = t;
    }
  }
  r.playUs += esp_timer_get_time() - begin;
  measuring = false;
  sceneEnd();
  if (pass.extra == Extra::WifiConnect) wifiStop();
}

void runPass(int index) {
  const Pass& pass = kPasses[index];
  char title[16];
  snprintf(title, sizeof(title), "Test %d", index + 1);
  showText(title, pass.screen);
  delay(900);

  // Pass 5: LVGL draws in the small fast memory inside the chip instead of
  // the large external one.
  lv_disp_drv_t* drv = lv_disp_get_default()->driver;
  lv_disp_draw_buf_t* normal = drv->draw_buf;
  static lv_disp_draw_buf_t fast;
  lv_color_t* fastMemory = nullptr;
  if (pass.extra == Extra::FastBuffer) {
    constexpr uint32_t kPixels = 480 * 20;
    fastMemory = static_cast<lv_color_t*>(heap_caps_malloc(kPixels * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (fastMemory == nullptr) {
      note("Pass 5 skipped: not enough fast memory");
      return;
    }
    lv_disp_draw_buf_init(&fast, fastMemory, nullptr, kPixels);
    drv->draw_buf = &fast;
  }
  for (int mode = 0; mode < 2; mode++) play(pass, mode == 0, results[index][mode]);
  drv->draw_buf = normal;
  heap_caps_free(fastMemory);
}

// ----------------------------------------------------------------- report ----

void printReport() {
  Serial.println("\n===== REPORT START =====");
  Serial.print(notes);
  for (int mode = 0; mode < 2; mode++) {
    Serial.println(mode == 0 ? "\nFixed 12 steps a second. Times in ms, limit is 83.3:"
                             : "\nAs fast as possible:");
    Serial.println("pass                    fps  average  longest  at s  late  | scene  lvgl  copy  screen%");
    for (int i = 0; i < kPassCount; i++) {
      const Result& r = results[i][mode];
      if (r.frames == 0) continue;
      const float n = r.frames * 1000.0f;
      Serial.printf("%-20s %6.1f %8.1f %8.1f %5.2f %5lu  | %5.1f %5.1f %5.1f %7.1f\n", kPasses[i].name,
                    r.frames * 1e6f / r.playUs, (r.sceneUs + r.renderUs + r.copyUs) / n,
                    r.longestUs / 1000.0f, r.longestAt, static_cast<unsigned long>(r.late), r.sceneUs / n,
                    r.renderUs / n, r.copyUs / n, r.pixels * 100.0f / r.frames / (480 * 480));
    }
  }
  Serial.println("===== REPORT END =====");
}

// What was seen at the last power-on. Kept through a reset, because opening
// the serial monitor can reset the board.
struct PowerOn {
  uint32_t marker;
  uint32_t programMs, displayMs, pictureMs;
  char clock[64];
};
constexpr uint32_t kPowerOnMarker = 0xF11687AD;
RTC_NOINIT_ATTR PowerOn powerOn;

// The clock chip (PCF85063) has one byte of memory that is free to use. It
// survives only when the chip keeps its power.
void checkClockChip(char* out, size_t size) {
  constexpr uint8_t kAddress = 0x51, kRamByte = 0x03, kMarker = 0xA5;
  Wire.beginTransmission(kAddress);
  Wire.write(kRamByte);
  if (Wire.endTransmission() != 0 || Wire.requestFrom(kAddress, static_cast<uint8_t>(2)) != 2) {
    snprintf(out, size, "no answer");
    return;
  }
  const uint8_t ram = Wire.read(), seconds = Wire.read();
  snprintf(out, size, "%s, stop flag %s", ram == kMarker ? "kept running without power" : "lost power or first run",
           seconds & 0x80 ? "set" : "clear");
  Wire.beginTransmission(kAddress);
  Wire.write(kRamByte);
  Wire.write(kMarker);
  Wire.endTransmission();
}

}  // namespace

void setup() {
  // Time since power-on, bootloader included. This counter keeps running
  // through a reset, so it only says something right after a power-on.
  const uint32_t programMs = esp_rtc_get_time_us() / 1000;
  const bool isPowerOn = esp_reset_reason() == ESP_RST_POWERON;
  Serial.begin(115200);
  const bool ok = displayInit();
  const uint32_t displayMs = esp_rtc_get_time_us() / 1000;
  if (ok) {
    showText("Flight Radar", "Testprogramma opstartanimatie");
    displaySetBacklight(100);
  }
  if (isPowerOn) {
    powerOn.marker = kPowerOnMarker;
    powerOn.programMs = programMs;
    powerOn.displayMs = displayMs;
    powerOn.pictureMs = esp_rtc_get_time_us() / 1000;
    checkClockChip(powerOn.clock, sizeof(powerOn.clock));
  }

  delay(2500);  // Time for the serial monitor to connect
  note("Startup animation test, built " __DATE__ " " __TIME__);
  if (powerOn.marker == kPowerOnMarker) {
    note("Last power-on: program after %lu ms, display ready %lu ms, first picture and light %lu ms",
         static_cast<unsigned long>(powerOn.programMs), static_cast<unsigned long>(powerOn.displayMs),
         static_cast<unsigned long>(powerOn.pictureMs));
    note("Clock chip at the last power-on: %s", powerOn.clock);
  } else {
    note("No power-on seen yet: unplug the board for a minute and plug it in again");
  }
  if (!ok) {
    note("Display setup failed, stopping");
    return;
  }

  sceneBuffer = static_cast<lv_color_t*>(heap_caps_malloc(kSceneBufferBytes, MALLOC_CAP_SPIRAM));
  spriteBuffer = static_cast<uint8_t*>(heap_caps_malloc(kSpriteBufferBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (sceneBuffer == nullptr || spriteBuffer == nullptr) {
    note("Not enough memory, stopping");
    return;
  }
  note("Free memory with all buffers: %u kB fast, %u kB external",
       static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
       static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));

  lv_disp_drv_t* drv = lv_disp_get_default()->driver;
  panelFlush = drv->flush_cb;
  drv->flush_cb = timedFlush;

  for (int round = 1; round <= kRounds; round++) {
    for (int i = 0; i < kPassCount; i++) {
      Serial.printf("Round %d of %d, pass %s\n", round, kRounds, kPasses[i].name);
      runPass(i);
    }
  }
  Preferences prefs;
  prefs.begin("bench", false);
  prefs.clear();
  prefs.end();
  showText("Klaar", "Kopieer het rapport uit de monitor");
}

// The report comes back every 10 s, so the monitor can be opened later.
void loop() {
  printReport();
  delay(10000);
}
