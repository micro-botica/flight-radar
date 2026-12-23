// Location profiles: when switching the active profile writes to flash.
#include "../src/data/profile_core.h"
#include "test_check.h"

static void testActiveChange() {
  // Reconnecting to the network of the profile that is already active: no
  // flash write and no listeners.
  profilecore::ActiveChange c = profilecore::activeChange(1, 1, 1);
  CHECK(!c.save);
  CHECK(!c.notify);

  // Another profile: save and notify.
  c = profilecore::activeChange(1, 1, 2);
  CHECK(c.save);
  CHECK(c.notify);

  // First profile added (nothing active yet): save and notify.
  c = profilecore::activeChange(-1, -1, 0);
  CHECK(c.save);
  CHECK(c.notify);

  // Stored index was out of range and fell back to 0 on load: selecting 0
  // fixes the stored value without telling the listeners again.
  c = profilecore::activeChange(5, 0, 0);
  CHECK(c.save);
  CHECK(!c.notify);
}

void runProfileTests() { testActiveChange(); }
