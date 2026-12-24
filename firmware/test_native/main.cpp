// Host-side tests, no board needed. Each test_<area>.cpp covers one part of
// the firmware; main() runs them all and fails when any check fails.
//   pio run -d firmware -e native && firmware/.pio/build/native/program
#include <stdio.h>

#include "test_check.h"

int failures = 0;

int main() {
  runWifiTests();
  runSetupTests();
  runNavigationTests();
  runClockTests();
  runWeatherTests();
  runRadarTests();
  runAircraftTests();
  runStatusTests();
  runOtaTests();
  runListTests();
  runDetailTests();
  runSettingsTests();
  runProfileLinkTests();
  runVersionTests();
  runProfileTests();
  runWebPinTests();
  runDisplayTests();
  runLocationTests();
  runFetchHealthTests();
  runBackgroundTests();
  runNoDataTests();
  if (failures) {
    printf("%d check(s) failed\n", failures);
    return 1;
  }
  puts("all tests passed");
  return 0;
}
