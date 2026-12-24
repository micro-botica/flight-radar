#pragma once

#include <lvgl.h>

// "Profielen op je telefoon" (issue #202): a page over the settings screen with
// a QR code that opens the profile page of the board on a phone. The page
// itself asks for the PIN (#200), which is not shown here: it stays on the
// clock, behind a long press.

// Builds the hidden page inside the settings screen, on top of its content.
void profileQrCreate(lv_obj_t* settingsScreen);

void profileQrOpen();
void profileQrClose();

// The IP address of the board on the Wi-Fi network, or "" without Wi-Fi. The
// page then says so instead of showing a code. Safe to call at any time.
void profileQrSetAddress(const char* address);
