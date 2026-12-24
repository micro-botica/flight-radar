#pragma once

// Pure logic of the QR code to the profile page (issue #202), free of LVGL so
// it can be tested on a PC: which link the code holds and where it is drawn.

#include <stddef.h>
#include <stdio.h>

// The name of the board on the network (ProfileWeb::kHostname, main.cpp checks
// that they match), shown for who would rather type.
constexpr const char* kProfilePageName = "flightradar.local";
constexpr size_t kProfileUrlSize = 32;

// Layout, after docs/design/schermen/status-instellen.png. The code is 25 x 25
// modules for every IPv4 link, so 6 px per module inside 168 px, with 17 px of
// white around it.
constexpr int kProfileQrTitleY = 56;
constexpr int kProfileQrPanelY = 88;
constexpr int kProfileQrPanelSize = 184;
constexpr int kProfileQrPanelRadius = 10;
constexpr int kProfileQrSize = 168;
constexpr int kProfileQrOrY = 284;    // "of open in je browser"
constexpr int kProfileQrNameY = 303;  // "flightradar.local"
constexpr int kProfileQrWifiY = 341;  // "Je telefoon moet op dezelfde wifi zitten"
constexpr int kProfileQrPinY = 363;   // Where to find the PIN

// Longest link that still fits the 25 x 25 code (version 2, error correction
// medium, as LVGL uses).
constexpr size_t kProfileQrMaxLink = 26;

// The link in the QR code: "http://192.168.1.50". It holds the IP address and
// not the name, because the board cannot know whether a phone finds
// flightradar.local, and the address always works. It never holds the PIN of
// the page (#200): only an IPv4 address is accepted. Returns false, with an
// empty `out`, when there is no usable address (no Wi-Fi).
inline bool profileLinkUrl(const char* address, char* out, size_t size) {
  if (size > 0) out[0] = '\0';
  if (address == nullptr) return false;
  int parts = 0;
  int digits = 0;
  int value = 0;
  int sum = 0;
  for (const char* p = address;; p++) {
    if (*p >= '0' && *p <= '9') {
      value = value * 10 + (*p - '0');
      if (++digits > 3 || value > 255) return false;
      continue;
    }
    if ((*p != '.' && *p != '\0') || digits == 0) return false;
    parts++;
    sum += value;
    digits = 0;
    value = 0;
    if (*p == '\0') break;
  }
  if (parts != 4 || sum == 0) return false;  // 0.0.0.0: not connected
  snprintf(out, size, "http://%s", address);
  return true;
}
