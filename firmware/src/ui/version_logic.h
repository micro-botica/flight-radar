#pragma once

// Pure logic of the version page (issue #63), free of LVGL so it can be
// tested on a PC: the build date in Dutch and where everything is drawn.

#include <stddef.h>
#include <stdio.h>
#include <string.h>

// Layout, with the text sizes and the title of the QR code page
// (profile_link_logic.h). Values are the top y of each line.
constexpr int kVersionTitleY = 56;
constexpr int kVersionLabelY = 174;      // "Versie"
constexpr int kVersionValueY = 193;      // "v0.2.0"
constexpr int kVersionDateLabelY = 258;  // "Gebouwd op"
constexpr int kVersionDateValueY = 277;  // "24 december 2026"
constexpr int kVersionTextWidth = 360;   // A longer version ends in dots

constexpr size_t kVersionTextSize = 32;

// Shown when the version or the date is missing.
constexpr const char* kVersionUnknown = "onbekend";

// The version as it is, or "onbekend" when there is none.
inline void versionText(const char* version, char* out, size_t size) {
  const bool known = version != nullptr && version[0] != '\0';
  snprintf(out, size, "%s", known ? version : kVersionUnknown);
}

// Turns the date of the compiler (__DATE__, "Dec  4 2026") into
// "4 december 2026". Anything else becomes "onbekend".
inline void versionDateText(const char* compilerDate, char* out, size_t size) {
  static constexpr const char* kEnglish = "JanFebMarAprMayJunJulAugSepOctNovDec";
  static constexpr const char* kDutch[12] = {"januari",   "februari", "maart",    "april",
                                             "mei",       "juni",     "juli",     "augustus",
                                             "september", "oktober",  "november", "december"};
  char name[4] = "";
  int day = 0;
  int year = 0;
  if (compilerDate != nullptr && sscanf(compilerDate, "%3s %d %d", name, &day, &year) == 3 &&
      day >= 1 && day <= 31 && year >= 2000 && year <= 9999) {
    for (int m = 0; m < 12; m++) {
      if (strncmp(name, kEnglish + 3 * m, 3) == 0) {
        snprintf(out, size, "%d %s %d", day, kDutch[m], year);
        return;
      }
    }
  }
  snprintf(out, size, "%s", kVersionUnknown);
}
