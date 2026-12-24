// Version page (#63): the texts and their place on the screen.
#include <string.h>

#include <initializer_list>

#include "../include/fw_version.h"
#include "../src/ui/settings_logic.h"
#include "../src/ui/version_logic.h"
#include "test_check.h"

static bool dateIs(const char* compilerDate, const char* expected) {
  char out[kVersionTextSize];
  versionDateText(compilerDate, out, sizeof(out));
  return strcmp(out, expected) == 0;
}

static void testDate() {
  puts("version: build date in Dutch");
  CHECK(dateIs("Dec 24 2026", "24 december 2026"));
  CHECK(dateIs("Jan  4 2027", "4 januari 2027"));  // The compiler pads with a space
  CHECK(dateIs("Mar 31 2027", "31 maart 2027"));
  CHECK(dateIs("May  1 2027", "1 mei 2027"));
  CHECK(dateIs("Oct 10 2027", "10 oktober 2027"));
  CHECK(dateIs("Sep 30 2027", "30 september 2027"));  // The longest one
  for (const char* bad : {"", "24-12-2026", "Foo 24 2026", "anF 24 2026", "Dec 0 2026",
                          "Dec 32 2026", "Dec 24", "??? ?? ????"}) {
    CHECK(dateIs(bad, kVersionUnknown));
  }
  CHECK(dateIs(nullptr, kVersionUnknown));
  CHECK(!dateIs(FW_BUILD_DATE, kVersionUnknown));  // What this compiler writes
}

static void testVersion() {
  puts("version: shown as it is, never empty");
  char out[kVersionTextSize];
  versionText("v0.3.0-beta1", out, sizeof(out));
  CHECK(strcmp(out, "v0.3.0-beta1") == 0);
  versionText("dev", out, sizeof(out));
  CHECK(strcmp(out, "dev") == 0);
  versionText("", out, sizeof(out));
  CHECK(strcmp(out, kVersionUnknown) == 0);
  versionText(nullptr, out, sizeof(out));
  CHECK(strcmp(out, kVersionUnknown) == 0);
}

static void testLayout() {
  puts("version: button and texts stay inside the round screen");
  // The button mirrors the one to the QR code and keeps 10 px from the edge.
  CHECK(kSettingsInfoX + 48 + kSettingsPhoneX == 480);
  const int dx = 240 - (kSettingsInfoX + 24);
  const int dy = kSettingsDoneY + 24 - 240;
  CHECK(dx * dx + dy * dy <= (230 - 24) * (230 - 24));
  CHECK(kSettingsInfoX + 48 + 8 <= 240 - kSettingsDoneWidth / 2);
  // The widest line, at the corners furthest from the middle (34 px high).
  const int half = kVersionTextWidth / 2;
  for (int y : {kVersionValueY, kVersionDateValueY + 34}) {
    CHECK(half * half + (y - 240) * (y - 240) <= 230 * 230);
  }
  CHECK(kVersionDateValueY + 34 <= kSettingsDoneY);
}

void runVersionTests() {
  testDate();
  testVersion();
  testLayout();
}
