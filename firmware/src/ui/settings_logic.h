#pragma once

// Pure rules of the settings screen (issues #58 and #21), free of LVGL so they
// can be tested on a PC: switching profiles with the arrows, the range per
// profile, the texts on the screen and which changes need to be saved.

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "model/device_settings.h"
#include "radar_logic.h"

// Layout measured from docs/design/schermen/instellingen.png (600 px wide,
// so every value is the design value times 0.8). All rows are 292 px wide and
// start at x = 94; values are the top y of each element.
constexpr int kSettingsRowX = 94;
constexpr int kSettingsRowWidth = 292;
constexpr int kSettingsTitleY = 44;          // "Instellingen", Space Grotesk 600 22 px
constexpr int kSettingsProfileLabelY = 79;   // "Locatieprofiel" and "1 van 3"
constexpr int kSettingsProfileY = 103;       // Arrows and the name pill, 48 px high
constexpr int kSettingsRangeLabelY = 162;    // "Bereik"
constexpr int kSettingsRangeY = 186;         // 20, 40 and 80 km, 48 px high
constexpr int kSettingsBrightnessLabelY = 244;  // "Helderheid" and "70%"
constexpr int kSettingsBrightnessY = 266;    // Minus, bar and plus, 48 px high
constexpr int kSettingsNightY = 328;         // Night mode row, 48 px high
constexpr int kSettingsDoneY = 394;          // "Gereed", 48 px high
constexpr int kSettingsDoneWidth = 140;
constexpr int kSettingsPhoneX = 318;         // Round button to the QR code, right of "Gereed" (#202)
constexpr int kSettingsInfoX = 114;          // Round button to the version, left of "Gereed" (#63)
constexpr int kSettingsNamePillWidth = 176;  // Between the two 48 px arrows
constexpr int kSettingsRangePillWidth = 91;  // Selected range, 40 px high
constexpr int kSettingsRangePillHeight = 40;
constexpr int kSettingsBarWidth = 172;       // Brightness bar, between minus and plus
constexpr int kSettingsBarHeight = 10;
constexpr int kSettingsToggleWidth = 52;     // Night mode switch
constexpr int kSettingsToggleHeight = 28;
constexpr int kSettingsToggleKnob = 22;

// Profiles the screen can hold. The same as PROFILE_MAX_COUNT in
// model/profile.h (main.cpp checks that they match); that header needs
// Arduino, this one must not.
constexpr int kSettingsMaxProfiles = 8;
constexpr size_t kSettingsNameSize = 33;  // 32 bytes of UTF-8 plus the end

// Night mode window, shown under "Nachtmodus" (issue #23): 23:00 to 7:00.
constexpr int kNightStartMinute = 23 * 60;
constexpr int kNightEndMinute = 7 * 60;

// Whether night mode is on now: the switch is on, the local time is known and
// inside the window, which runs past midnight. Unknown time means day.
constexpr bool nightModeActive(bool nightAuto, bool timeKnown, int minuteOfDay) {
  return nightAuto && timeKnown &&
         (minuteOfDay >= kNightStartMinute || minuteOfDay < kNightEndMinute);
}

// What the settings screen edits. The screen starts from a copy of the saved
// values when it opens and hands the result back when it closes.
struct SettingsDraft {
  int profileCount = 0;
  int activeProfile = -1;  // -1 when there are no profiles
  char names[kSettingsMaxProfiles][kSettingsNameSize] = {};
  int rangeKm[kSettingsMaxProfiles] = {};  // Per profile: 20, 40 or 80
  DeviceSettings device;
};

// What changed between the saved values and the result of the screen. Only
// these are written to flash: a flash write can disturb the display (#173).
struct SettingsChanges {
  bool activeChanged = false;
  bool rangeChanged[kSettingsMaxProfiles] = {};
  bool deviceChanged = false;

  bool any() const {
    if (activeChanged || deviceChanged) return true;
    for (bool r : rangeChanged) {
      if (r) return true;
    }
    return false;
  }
};

// The profile after `index` (direction > 0) or before it (direction < 0),
// wrapping around, so the arrows work for any number of profiles. Returns -1
// when there are no profiles.
constexpr int settingsCycleProfile(int index, int count, int direction) {
  return count <= 0 ? -1
         : index < 0 || index >= count
             ? 0
             : (index + (direction > 0 ? 1 : direction < 0 ? count - 1 : 0)) % count;
}

// Index of `rangeKm` in kRadarRangesKm, or the index of the default range
// when it is not one of them.
constexpr int settingsRangeIndex(int rangeKm) {
  for (int i = 0; i < kRadarRangeCount; i++) {
    if (kRadarRangesKm[i] == rangeKm) return i;
  }
  for (int i = 0; i < kRadarRangeCount; i++) {
    if (kRadarRangesKm[i] == kRadarDefaultRangeKm) return i;
  }
  return 0;
}

// A range the radar supports: `rangeKm` itself, or the default.
constexpr int settingsValidRange(int rangeKm) { return kRadarRangesKm[settingsRangeIndex(rangeKm)]; }

// Copies a profile name into `out` (kSettingsNameSize bytes). A name that is
// too long is cut at a whole UTF-8 character, so "é" never ends up half.
inline void settingsCopyName(const char* name, char* out) {
  size_t n = 0;
  if (name != nullptr) {
    while (name[n] != '\0' && n < kSettingsNameSize - 1) n++;
    // Cut back to the start of a character when we stopped inside one.
    if (name[n] != '\0') {
      while (n > 0 && (static_cast<unsigned char>(name[n]) & 0xC0) == 0x80) n--;
    }
    for (size_t i = 0; i < n; i++) out[i] = name[i];
  }
  out[n] = '\0';
}

// "1 van 3" above the profile name. Empty when there are no profiles.
inline void settingsProfileCounter(int index, int count, char* out, size_t size) {
  if (count <= 0 || index < 0 || index >= count) {
    snprintf(out, size, "%s", "");
    return;
  }
  snprintf(out, size, "%d van %d", index + 1, count);
}

// "70%" above the brightness bar.
inline void settingsBrightnessText(int percent, char* out, size_t size) {
  snprintf(out, size, "%d%%", brightnessClamp(percent));
}

// Width in pixels of the filled part of the brightness bar.
constexpr int settingsBarFill(int percent, int barWidth) {
  return brightnessClamp(percent) * barWidth / kBrightnessMax;
}

// "Van 23:00 tot 7:00" under "Nachtmodus".
inline void settingsNightText(char* out, size_t size) {
  snprintf(out, size, "Van %d:%02d tot %d:%02d", kNightStartMinute / 60, kNightStartMinute % 60,
           kNightEndMinute / 60, kNightEndMinute % 60);
}

// Compares the values the screen opened with (`saved`) and its result. Profiles are
// compared by position; a draft with another number of profiles (the list
// changed on the phone while the screen was open) changes no profile.
inline SettingsChanges settingsDiff(const SettingsDraft& saved, const SettingsDraft& result) {
  SettingsChanges c;
  c.deviceChanged = saved.device != result.device;
  if (saved.profileCount != result.profileCount) return c;
  const int count = result.profileCount < kSettingsMaxProfiles ? result.profileCount
                                                               : kSettingsMaxProfiles;
  c.activeChanged = count > 0 && result.activeProfile >= 0 && result.activeProfile < count &&
                    result.activeProfile != saved.activeProfile;
  for (int i = 0; i < count; i++) {
    c.rangeChanged[i] = settingsValidRange(result.rangeKm[i]) != saved.rangeKm[i];
  }
  return c;
}
