#pragma once

// The heaviest part of the startup animation "Thuiskomen" (0.4 to 2.7 s) and
// the sweep of "Gevonden", drawn in different ways so they can be compared.
//
// No Arduino in here: the same code runs on a PC to check the picture.

#include <lvgl.h>
#include <stddef.h>

enum class Method {
  // Rings and trail in a picture in memory, only the changed pieces redrawn.
  // Airplane from ready-made 4 bit images.
  Canvas,
  // As Canvas, but the airplane is one 16 bit image that LVGL turns live.
  LiveTurn,
  // Rings and trail as lv_arc and lv_line objects.
  ArcObjects,
  // The four sweep lines of "Gevonden", in a picture in memory.
  Sweep,
};

constexpr size_t kSceneBufferBytes = 480 * 480 * sizeof(lv_color_t);
constexpr float kSceneStart = 0.4f;  // Seconds in the design timeline
constexpr float kSceneEnd = 2.7f;
constexpr float kSweepStart = 0.33f;
constexpr float kSweepEnd = 1.35f;

// Builds the scene on the active screen. `buffer` holds kSceneBufferBytes and
// `spriteBuffer` kSpriteBufferBytes; both stay in use until sceneEnd().
constexpr size_t kSpriteBufferBytes = 64 + 96 * 96 / 2;
void sceneBegin(Method method, bool night, lv_color_t* buffer, uint8_t* spriteBuffer);

// Moves everything to time t (seconds). Drawing happens in lv_refr_now().
void sceneFrame(float t);

void sceneEnd();
