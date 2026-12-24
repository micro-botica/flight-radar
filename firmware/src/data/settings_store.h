#pragma once

#include "model/device_settings.h"

// Keeps the device settings (brightness, night mode automatic) in NVS, in a
// namespace of their own: ProfileStore clears its namespace on every save.
// The range is stored with each location profile instead (ProfileStore).
class SettingsStore {
 public:
  // Loads the settings. Defaults when nothing was saved yet.
  void begin();

  const DeviceSettings& get() const { return settings_; }

  // Saves `settings` when they differ from the saved ones. Returns true when
  // something was written. Writes only on a real change: a flash write can
  // disturb the display (issue #173).
  bool save(const DeviceSettings& settings);

 private:
  DeviceSettings settings_;
};
