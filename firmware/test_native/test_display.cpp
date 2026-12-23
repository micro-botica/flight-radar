// Display: timing of the writes behind the panel scan-out (issue #205).
#include <stdint.h>
#include <stdio.h>

#include <initializer_list>

#include "../src/ui/scanout_logic.h"
#include "test_check.h"

namespace {

// The board's timing: 548 clocks per line, 499 lines, 12 MHz.
constexpr ScanoutTiming kTiming = {scanoutFrameUs(548u * 499u, 12000000u), 499, 19, 4};

void testFrameTime() {
  puts("scan-out frame and row times follow the panel timing");
  CHECK(kTiming.frameUs == 22788);
  CHECK(scanoutFrameUs(100, 0) == 0);
  CHECK(scanoutRowDoneUs(kTiming, 0) == 22788u * 24u / 499u);
  for (int row = 1; row < 480; row++) {
    CHECK(scanoutRowDoneUs(kTiming, row) > scanoutRowDoneUs(kTiming, row - 1));
  }
  // The bottom rows are only read early in the next frame.
  CHECK(scanoutRowDoneUs(kTiming, 479) > kTiming.frameUs);
}

void testFirstWait() {
  puts("the first band waits until the panel has just read past it");
  const uint32_t ready100 = scanoutRowDoneUs(kTiming, 100);
  CHECK(scanoutFirstWaitUs(kTiming, 100, 0, 2000) == ready100);
  CHECK(scanoutFirstWaitUs(kTiming, 100, ready100 - 10, 2000) == 10);
  // Passed a moment ago: go now.
  CHECK(scanoutFirstWaitUs(kTiming, 100, ready100, 2000) == 0);
  CHECK(scanoutFirstWaitUs(kTiming, 100, ready100 + 1500, 2000) == 0);
  // Passed long ago: wait for the same row in the next frame.
  CHECK(scanoutFirstWaitUs(kTiming, 100, ready100 + 5000, 2000) == kTiming.frameUs - 5000);
  // A missed vsync interrupt counts as a whole frame.
  CHECK(scanoutFirstWaitUs(kTiming, 100, kTiming.frameUs, 2000) == ready100);
  // Bottom rows: ready early in the next frame.
  const uint32_t ready479 = scanoutRowDoneUs(kTiming, 479) - kTiming.frameUs;
  CHECK(scanoutFirstWaitUs(kTiming, 479, 0, 0) == ready479);
  CHECK(scanoutFirstWaitUs(kTiming, 479, kTiming.frameUs - 100, 0) == ready479 + 100);
  // No timing: never wait.
  const ScanoutTiming none = {0, 499, 19, 4};
  CHECK(scanoutFirstWaitUs(none, 100, 1234, 0) == 0);
}

void testLaterBands() {
  puts("later bands wait for the panel in the same frame, and skip when late");
  const uint32_t ref = 1000000;
  const uint32_t ready200 = scanoutRowDoneUs(kTiming, 200);
  CHECK(scanoutReferenceUs(kTiming, 100, ref + scanoutRowDoneUs(kTiming, 100)) == ref);
  CHECK(scanoutBandWaitUs(kTiming, 200, ref, ref) == ready200);
  CHECK(scanoutBandWaitUs(kTiming, 200, ref, ref + ready200 - 7) == 7);
  CHECK(scanoutBandWaitUs(kTiming, 200, ref, ref + ready200) == 0);
  CHECK(scanoutBandWaitUs(kTiming, 200, ref, ref + ready200 + 3000) == 0);
  // Works across the wrap of the 32-bit microsecond clock.
  const uint32_t wrapRef = 0xFFFFFF00u;
  CHECK(scanoutBandWaitUs(kTiming, 200, wrapRef, wrapRef + 50) == ready200 - 50);
}

// Simulates a sweep redraw: bands of 20 rows rendered one after the other.
// Each band must be written after the panel read past it in one frame and
// before it reads it again in the next, so the next frame is all new.
void testCoherentRedraw() {
  puts("a redraw lands whole in one frame for any vsync phase");
  const int firstRow = 150;
  const int bands = 9;
  const uint32_t renderUs = 1500;  // Per band
  for (uint32_t clock0 : {0u, 0xFFFF0000u}) {
    for (uint32_t phase = 0; phase < kTiming.frameUs; phase += 997) {
      // Vsync at clock0, the first band is rendered by clock0 + phase.
      uint32_t now = clock0 + phase;
      uint32_t ref = 0;
      bool ok = true;
      for (int b = 0; b < bands; b++) {
        const int top = firstRow + b * 20;
        const int bottom = top + 19;
        if (b == 0) {
          const uint32_t wait = scanoutFirstWaitUs(kTiming, bottom, now - clock0, 2000);
          now += wait;
          ref = scanoutReferenceUs(kTiming, bottom, now);
        } else {
          now += scanoutBandWaitUs(kTiming, bottom, ref, now);
        }
        const uint32_t sinceRef = now - ref;
        // Read past the bottom row (no margin) in the reference frame...
        const uint32_t passed = kTiming.frameUs * (19u + bottom + 1u) / 499u;
        // ...and not yet back at the top row in the next frame, even if row 0
        // came right after the vsync interrupt.
        const uint32_t next = kTiming.frameUs + kTiming.frameUs * top / 499u;
        if (sinceRef < passed || sinceRef >= next) ok = false;
        now += renderUs;
      }
      CHECK(ok);
    }
  }
}

}  // namespace

void runDisplayTests() {
  testFrameTime();
  testFirstWait();
  testLaterBands();
  testCoherentRedraw();
}
