// Settings screen (#58, #21): brightness steps, profile arrows, range per
// profile, texts, what needs saving and the stored format.
#include <stdio.h>
#include <string.h>

#include <initializer_list>

#include "../src/ui/navigation_logic.h"
#include "../src/ui/settings_logic.h"
#include "test_check.h"

static void testBrightness() {
  puts("settings: brightness in steps of 10%, between 10% and 100%");
  CHECK(brightnessStep(70, 1) == 80);
  CHECK(brightnessStep(70, -1) == 60);
  CHECK(brightnessStep(100, 1) == 100);
  CHECK(brightnessStep(10, -1) == 10);
  CHECK(brightnessStep(15, 0) == 20);  // Off the grid: rounded to it
  CHECK(brightnessClamp(0) == 10);
  CHECK(brightnessClamp(250) == 100);
  CHECK(brightnessClamp(44) == 40);
  int b = 10;
  for (int i = 0; i < 20; i++) b = brightnessStep(b, 1);
  CHECK(b == 100);
  CHECK(settingsBarFill(70, 172) == 120);
  CHECK(settingsBarFill(100, 172) == 172);
  CHECK(settingsBarFill(10, 172) == 17);
  char text[8];
  settingsBrightnessText(70, text, sizeof(text));
  CHECK(strcmp(text, "70%") == 0);
}

static void testProfileCycle() {
  puts("settings: profile arrows wrap around for any number of profiles");
  CHECK(settingsCycleProfile(0, 3, 1) == 1);
  CHECK(settingsCycleProfile(2, 3, 1) == 0);
  CHECK(settingsCycleProfile(0, 3, -1) == 2);
  CHECK(settingsCycleProfile(0, 1, 1) == 0);
  CHECK(settingsCycleProfile(0, 1, -1) == 0);
  CHECK(settingsCycleProfile(0, 0, 1) == -1);
  CHECK(settingsCycleProfile(5, 3, 1) == 0);  // Bad index: back to the first
  CHECK(settingsCycleProfile(7, 8, 1) == 0);
  int i = 0;
  for (int n = 0; n < 8; n++) i = settingsCycleProfile(i, 8, -1);
  CHECK(i == 0);
  char text[16];
  settingsProfileCounter(0, 3, text, sizeof(text));
  CHECK(strcmp(text, "1 van 3") == 0);
  settingsProfileCounter(-1, 0, text, sizeof(text));
  CHECK(strcmp(text, "") == 0);
}

static void testRange() {
  puts("settings: range is 20, 40 or 80 km, anything else falls back to 40");
  CHECK(settingsRangeIndex(20) == 0);
  CHECK(settingsRangeIndex(40) == 1);
  CHECK(settingsRangeIndex(80) == 2);
  CHECK(settingsRangeIndex(55) == 1);
  CHECK(settingsValidRange(80) == 80);
  CHECK(settingsValidRange(0) == 40);
}

static void testNames() {
  puts("settings: long profile names are cut at a whole character");
  char out[kSettingsNameSize];
  settingsCopyName("Thuis", out);
  CHECK(strcmp(out, "Thuis") == 0);
  settingsCopyName(nullptr, out);
  CHECK(out[0] == '\0');
  // 31 ASCII characters and then a 2-byte "é": the "é" does not fit whole.
  char longName[64];
  memset(longName, 'a', 31);
  strcpy(longName + 31, "\xC3\xA9xyz");
  settingsCopyName(longName, out);
  CHECK(strlen(out) == 31);
  // 32 ASCII characters fit exactly.
  memset(longName, 'b', 40);
  longName[40] = '\0';
  settingsCopyName(longName, out);
  CHECK(strlen(out) == 32);
  char nightText[32];
  settingsNightText(nightText, sizeof(nightText));
  CHECK(strcmp(nightText, "Van 23:00 tot 7:00") == 0);
}

static void testNightWindow() {
  puts("settings: night mode between 23:00 and 7:00, only when on and the time is known");
  CHECK(!nightModeActive(true, true, 22 * 60 + 59));
  CHECK(nightModeActive(true, true, 23 * 60));
  CHECK(nightModeActive(true, true, 23 * 60 + 59));
  CHECK(nightModeActive(true, true, 0));
  CHECK(nightModeActive(true, true, 6 * 60 + 59));
  CHECK(!nightModeActive(true, true, 7 * 60));
  CHECK(!nightModeActive(true, true, 14 * 60));
  CHECK(!nightModeActive(false, true, 2 * 60));
  CHECK(!nightModeActive(true, false, 0));  // Time unknown: day
}

static void testNightRings() {
  puts("radar: at night only the rings at half and full range");
  for (int i = 0; i < kRadarRingCount; i++) CHECK(radarRingVisible(i, false));
  CHECK(!radarRingVisible(0, true));
  CHECK(radarRingVisible(1, true));
  CHECK(!radarRingVisible(2, true));
  CHECK(radarRingVisible(3, true));
  CHECK(!radarRingVisible(-1, false));
  CHECK(!radarRingVisible(kRadarRingCount, false));
}

static SettingsDraft draftWith(int count, int active) {
  SettingsDraft d;
  d.profileCount = count;
  d.activeProfile = active;
  for (int i = 0; i < count; i++) d.rangeKm[i] = 40;
  return d;
}

static void testDiff() {
  puts("settings: only real changes are saved");
  const SettingsDraft saved = draftWith(3, 0);
  SettingsDraft same = saved;
  CHECK(!settingsDiff(saved, same).any());

  SettingsDraft r = saved;
  r.rangeKm[2] = 80;
  SettingsChanges c = settingsDiff(saved, r);
  CHECK(c.any());
  CHECK(c.rangeChanged[2]);
  CHECK(!c.rangeChanged[0]);
  CHECK(!c.activeChanged);
  CHECK(!c.deviceChanged);

  // Changed and changed back: nothing to save.
  r.rangeKm[2] = 40;
  CHECK(!settingsDiff(saved, r).any());

  SettingsDraft a = saved;
  a.activeProfile = 2;
  CHECK(settingsDiff(saved, a).activeChanged);
  a.activeProfile = 0;  // Round trip with the arrows
  CHECK(!settingsDiff(saved, a).any());

  SettingsDraft dev = saved;
  dev.device.brightness = 60;
  c = settingsDiff(saved, dev);
  CHECK(c.deviceChanged);
  CHECK(!c.activeChanged);
  dev.device.brightness = saved.device.brightness;
  dev.device.nightAuto = !saved.device.nightAuto;
  CHECK(settingsDiff(saved, dev).deviceChanged);

  // The profile list changed meanwhile (phone): no profile changes, but the
  // device settings still count.
  SettingsDraft other = draftWith(2, 1);
  other.device.brightness = 30;
  c = settingsDiff(saved, other);
  CHECK(!c.activeChanged);
  CHECK(!c.rangeChanged[0] && !c.rangeChanged[1]);
  CHECK(c.deviceChanged);

  // No profiles at all.
  const SettingsDraft none = draftWith(0, -1);
  CHECK(!settingsDiff(none, none).any());
}

static void testPacking() {
  puts("settings: stored as one value, bad values give the defaults");
  DeviceSettings s;
  s.brightness = 70;
  s.nightAuto = false;
  const DeviceSettings back = deviceSettingsUnpack(deviceSettingsPack(s));
  CHECK(back == s);
  s.nightAuto = true;
  s.brightness = 10;
  CHECK(deviceSettingsUnpack(deviceSettingsPack(s)) == s);
  const DeviceSettings defaults;
  CHECK(defaults.brightness == 100);
  CHECK(defaults.nightAuto);
  CHECK(deviceSettingsUnpack(0) == defaults);  // Nothing saved yet
  CHECK(deviceSettingsUnpack(0x02000150u) == defaults);  // Unknown version
  CHECK(deviceSettingsUnpack(0x01000105u) == defaults);  // 5%: below the minimum
  CHECK(deviceSettingsUnpack(0x01000096u) == defaults);  // 150%
  CHECK(deviceSettingsUnpack(0x01000123u) == defaults);  // 35%: off the grid
  CHECK(deviceSettingsUnpack(0x01000032u).brightness == 50);
  CHECK(!deviceSettingsUnpack(0x01000032u).nightAuto);
}

static void testNavigationToSettings() {
  puts("settings: open from every main screen, back to where they came from");
  CHECK(navTarget(Screen::Radar, Swipe::Down) == Screen::Settings);
  CHECK(navTarget(Screen::Clock, Swipe::Down) == Screen::Settings);
  CHECK(navTarget(Screen::Weather, Swipe::Down) == Screen::Settings);
  CHECK(navAfterSettings(Screen::Clock) == Screen::Clock);
  CHECK(navAfterSettings(Screen::Weather) == Screen::Weather);
  CHECK(navAfterSettings(Screen::Radar) == Screen::Radar);
  CHECK(navAfterSettings(Screen::List) == Screen::Radar);
  CHECK(navAfterSettings(Screen::Settings) == Screen::Radar);
}

static void testSettingsLayout() {
  puts("settings: rows centered and inside the round screen");
  CHECK(kSettingsRowX * 2 + kSettingsRowWidth == 480);
  // Every row corner keeps 10 px from the round edge.
  const int tops[] = {kSettingsProfileY, kSettingsRangeY, kSettingsBrightnessY, kSettingsNightY};
  for (int top : tops) {
    for (int y : {top, top + 48}) {
      const int dx = 240 - kSettingsRowX;
      const int dy = y - 240;
      CHECK(dx * dx + dy * dy <= 230 * 230);
    }
  }
  const int doneBottom = kSettingsDoneY + 48;
  const int dx = kSettingsDoneWidth / 2;
  CHECK(dx * dx + (doneBottom - 240) * (doneBottom - 240) <= 230 * 230);
}

void runSettingsTests() {
  testBrightness();
  testProfileCycle();
  testRange();
  testNames();
  testNightWindow();
  testNightRings();
  testDiff();
  testPacking();
  testNavigationToSettings();
  testSettingsLayout();
}
