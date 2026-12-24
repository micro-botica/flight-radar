#pragma once

// Goes back to the previous version when a version that came in over Wi-Fi
// does not work (issue #25). The bootloader starts a new version once "on
// trial". When the board restarts before this class approved the version (a
// crash, a watchdog, the power), the bootloader starts the previous one again.
// A version that hangs or has no picture is sent back from here after
// ota::HealthCheck::kDeadlineMs.
//
// A version flashed over USB is not on trial: there may be nothing to go back
// to.
namespace updateguard {

// Call early in setup(), before anything that can fail.
void begin();
// Call every loop with whether the display and the touch controller started.
void update(bool displayStarted, bool touchStarted);
// True while the running version is on trial.
bool pending();
// True when the last update was undone.
bool rolledBack();

}  // namespace updateguard
