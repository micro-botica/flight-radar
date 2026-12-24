#include "settings_store.h"

#include <Arduino.h>
#include <Preferences.h>

namespace {
constexpr const char* kNamespace = "settings";
constexpr const char* kKey = "dev";  // Packed DeviceSettings, see deviceSettingsPack()
}  // namespace

void SettingsStore::begin() {
  Preferences prefs;
  // Read-only open fails when the namespace does not exist yet: defaults.
  if (prefs.begin(kNamespace, true)) {
    settings_ = deviceSettingsUnpack(prefs.getUInt(kKey, 0));
    prefs.end();
  } else {
    settings_ = DeviceSettings();
  }
  Serial.printf("Settings: brightness %d%%, night mode %s\n", settings_.brightness,
                settings_.nightAuto ? "automatic" : "off");
}

bool SettingsStore::save(const DeviceSettings& settings) {
  const uint32_t packed = deviceSettingsPack(settings);
  if (packed == deviceSettingsPack(settings_)) return false;
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    Serial.println("Settings: could not open NVS");
    return false;
  }
  prefs.putUInt(kKey, packed);
  prefs.end();
  settings_ = deviceSettingsUnpack(packed);
  Serial.printf("Settings: saved, brightness %d%%, night mode %s\n", settings_.brightness,
                settings_.nightAuto ? "automatic" : "off");
  return true;
}
