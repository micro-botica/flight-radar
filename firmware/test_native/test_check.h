#pragma once

// Shared by all native test files: a failed CHECK prints the file and line
// and counts as a failure, main() reports the total.

#include <stdio.h>

extern int failures;

#define CHECK(cond)                                                  \
  do {                                                               \
    if (!(cond)) {                                                   \
      printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
      failures++;                                                    \
    }                                                                \
  } while (0)

void runWifiTests();  // test_wifi.cpp
void runSetupTests();  // test_setup.cpp
void runNavigationTests();  // test_navigation.cpp
void runClockTests();  // test_clock.cpp
void runWeatherTests();  // test_weather.cpp
void runRadarTests();  // test_radar.cpp
void runAircraftTests();  // test_aircraft.cpp
void runStatusTests();  // test_status.cpp
void runOtaTests();  // test_ota.cpp
void runListTests();  // test_list.cpp
void runDetailTests();  // test_detail.cpp
void runSettingsTests();  // test_settings.cpp
void runProfileLinkTests();  // test_profile_link.cpp
void runVersionTests();  // test_version.cpp
void runProfileTests();  // test_profile.cpp
void runWebPinTests();  // test_webpin.cpp
void runDisplayTests();  // test_display.cpp
void runLocationTests();  // test_location.cpp
void runFetchHealthTests();  // test_fetch_health.cpp
void runBackgroundTests();  // test_background.cpp
void runNoDataTests();  // test_no_data.cpp
