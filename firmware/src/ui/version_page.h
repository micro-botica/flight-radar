#pragma once

#include <lvgl.h>

// "Over deze radar" (issue #63): a page over the settings screen with the
// version of the firmware and the date it was built.

// Builds the hidden page inside the settings screen, on top of its content.
void versionPageCreate(lv_obj_t* settingsScreen);

void versionPageOpen();
void versionPageClose();

// The version, for example "v0.2.0", and the build date as the compiler writes
// it (__DATE__, "Dec 24 2026"). Safe to call at any time.
void versionPageSet(const char* version, const char* compilerDate);
