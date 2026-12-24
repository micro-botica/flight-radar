#pragma once

#include <lvgl.h>

#include "settings_logic.h"

// Settings screen (issues #58 and #21, docs/design/schermen/instellingen.png):
// the location profile with arrows, the range of that profile (20, 40 or
// 80 km), the brightness with minus and plus, night mode on or off, and
// "Gereed". It opens with a swipe down from a main screen. The round button next
// to "Gereed" shows the QR code to the profile page (profile_qr.h, #202), the
// one on the left the version of the firmware (version_page.h, #63).
//
// The screen edits a draft. When it opens it asks for the saved values
// (settingsScreenOnLoad), and when it closes, with "Gereed" or a swipe up, it
// hands the draft back (settingsScreenOnDone). The owner saves what changed.
// Brightness is applied at once while it changes (settingsScreenOnBrightness),
// so the user sees the result; it is only saved on close.

// Builds the screen inside `screen`. Called once by navInit().
void settingsScreenCreate(lv_obj_t* screen);

// Fills `draft` with the saved values. Without a callback the screen shows
// the defaults and no profiles.
using SettingsLoadFn = void (*)(SettingsDraft& draft);
void settingsScreenOnLoad(SettingsLoadFn fn);

// Gets the draft when the screen closes.
using SettingsDoneFn = void (*)(const SettingsDraft& draft);
void settingsScreenOnDone(SettingsDoneFn fn);

// Called with the new brightness in percent on every minus or plus.
using SettingsBrightnessFn = void (*)(int percent);
void settingsScreenOnBrightness(SettingsBrightnessFn fn);

// Navigation calls these when the screen opens and closes.
void settingsScreenOpen();
void settingsScreenClose();
