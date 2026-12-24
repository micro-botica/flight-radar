// QR code to the profile page (#202): the link and its place on the screen.
#include <stdio.h>
#include <string.h>

#include "../src/ui/profile_link_logic.h"
#include "../src/ui/settings_logic.h"
#include "test_check.h"

static void testLink() {
  puts("profile link: only an IP address of the board becomes a link");
  char url[kProfileUrlSize];
  CHECK(profileLinkUrl("192.168.1.50", url, sizeof(url)));
  CHECK(strcmp(url, "http://192.168.1.50") == 0);
  CHECK(profileLinkUrl("255.255.255.255", url, sizeof(url)));
  CHECK(strlen(url) <= kProfileQrMaxLink);  // The longest one still fits the code
  const char* bad[] = {"", "0.0.0.0", "123456", "1.2.3", "1.2.3.4.5", "1.2.3.", ".1.2.3",
                       "1..2.3", "1.2.3.256", "1.2.3.1234", "1.2.3.4?pin=123456", "a.b.c.d"};
  for (const char* b : bad) {
    CHECK(!profileLinkUrl(b, url, sizeof(url)));
    CHECK(url[0] == '\0');
  }
  CHECK(!profileLinkUrl(nullptr, url, sizeof(url)));
}

static void testLayout() {
  puts("profile link: button and code stay inside the round screen");
  // The round button next to "Gereed" keeps 10 px from the round edge.
  const int dx = kSettingsPhoneX + 24 - 240;
  const int dy = kSettingsDoneY + 24 - 240;
  CHECK(dx * dx + dy * dy <= (230 - 24) * (230 - 24));
  CHECK(kSettingsPhoneX >= 240 + kSettingsDoneWidth / 2 + 8);
  // White around the code: at least 2 modules of 6 px.
  const int code = kProfileQrSize / 25 * 25;
  CHECK((kProfileQrPanelSize - code) / 2 >= 2 * (kProfileQrSize / 25));
  CHECK(kProfileQrPanelY + kProfileQrPanelSize < kProfileQrOrY);
  CHECK(kProfileQrPinY + 20 <= kSettingsDoneY);
}

void runProfileLinkTests() {
  testLink();
  testLayout();
}
