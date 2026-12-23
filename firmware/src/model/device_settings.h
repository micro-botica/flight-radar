#pragma once

// Settings of the device itself, chosen on the settings screen (issue #58):
// screen brightness and whether night mode switches on by itself. Plain data
// without Arduino types, so the settings screen and the simulator can use it.
// The range is not here: it belongs to a location profile (Profile::rangeKm).

#include <stdint.h>

constexpr int kBrightnessMin = 10;   // Percent. Lower would look like "off".
constexpr int kBrightnessMax = 100;
constexpr int kBrightnessStep = 10;  // The minus and plus buttons
constexpr int kBrightnessDefault = 100;

struct DeviceSettings {
  int brightness = kBrightnessDefault;  // Percent, kBrightnessMin to kBrightnessMax
  // Night mode between 23:00 and 7:00 (issue #23). Only stored for now: night
  // mode itself reads this setting once it is built.
  bool nightAuto = true;
};

inline bool operator==(const DeviceSettings& a, const DeviceSettings& b) {
  return a.brightness == b.brightness && a.nightAuto == b.nightAuto;
}
inline bool operator!=(const DeviceSettings& a, const DeviceSettings& b) { return !(a == b); }

// Brightness on the 10% grid between kBrightnessMin and kBrightnessMax.
constexpr int brightnessClamp(int percent) {
  return percent < kBrightnessMin   ? kBrightnessMin
         : percent > kBrightnessMax ? kBrightnessMax
                                    : (percent + kBrightnessStep / 2) / kBrightnessStep *
                                          kBrightnessStep;
}

// One step of the minus (direction < 0) or plus (direction > 0) button.
constexpr int brightnessStep(int percent, int direction) {
  return brightnessClamp(brightnessClamp(percent) +
                         (direction > 0 ? kBrightnessStep : direction < 0 ? -kBrightnessStep : 0));
}

// The settings are stored as one 32-bit value: a version in the top byte, the
// night flag in bit 8 and the brightness in the low byte. One value means one
// small flash write when something changed.
constexpr uint32_t kDeviceSettingsVersion = 1;

constexpr uint32_t deviceSettingsPack(const DeviceSettings& s) {
  return (kDeviceSettingsVersion << 24) | (s.nightAuto ? 1u << 8 : 0u) |
         static_cast<uint32_t>(brightnessClamp(s.brightness) & 0xFF);
}

// Reads a packed value back. An unknown version or a value out of range gives
// the defaults, so a damaged or empty store never leaves the screen dark.
inline DeviceSettings deviceSettingsUnpack(uint32_t packed) {
  DeviceSettings s;
  if ((packed >> 24) != kDeviceSettingsVersion) return s;
  const int brightness = static_cast<int>(packed & 0xFF);
  if (brightness < kBrightnessMin || brightness > kBrightnessMax ||
      brightness % kBrightnessStep != 0) {
    return s;
  }
  s.brightness = brightness;
  s.nightAuto = (packed & (1u << 8)) != 0;
  return s;
}
