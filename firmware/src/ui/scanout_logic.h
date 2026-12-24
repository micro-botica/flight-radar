#pragma once

// Pure timing math that keeps LVGL from writing into the part of the frame
// buffer the panel is reading at that moment (tearing, issue #205). Free of
// Arduino and ESP-IDF so it can be tested on a PC.
//
// The RGB panel reads its single frame buffer top to bottom, one full frame
// every `frameUs` microseconds, starting a fixed number of lines after the
// vsync interrupt. LVGL renders a changed area in bands of a few rows, top to
// bottom, and hands each band over separately. If the panel passes the area
// while only some bands are written, that frame shows part of the old picture
// and part of the new one: a moving line breaks into pieces.
//
// The fix: write every band just after the panel has read past it (so this
// frame still shows the old picture there) and before the next frame comes
// back to it (so the next frame shows the whole new picture). All times are
// microseconds on one free running 32-bit clock; differences use unsigned
// arithmetic, so the clock may wrap around.

#include <stdint.h>

struct ScanoutTiming {
  uint32_t frameUs;   // Time of one full frame, blanking lines included
  int totalLines;     // Lines per frame, blanking lines included
  int leadLines;      // Lines between the vsync interrupt and row 0
  int marginLines;    // Extra lines to wait, for timing uncertainty
};

// Frame time in microseconds of a panel with `totalPixels` pixel clocks per
// frame (active and blanking) at `pixelClockHz`.
constexpr uint32_t scanoutFrameUs(uint32_t totalPixels, uint32_t pixelClockHz) {
  return pixelClockHz == 0
             ? 0
             : static_cast<uint32_t>((static_cast<uint64_t>(totalPixels) * 1000000u +
                                      pixelClockHz / 2) /
                                     pixelClockHz);
}

// Time after the vsync interrupt at which the panel has read all of `row`,
// plus the margin. Can be more than one frame for the bottom rows.
constexpr uint32_t scanoutRowDoneUs(const ScanoutTiming& t, int row) {
  return t.totalLines <= 0
             ? 0
             : static_cast<uint32_t>(static_cast<uint64_t>(t.frameUs) *
                                     static_cast<uint32_t>(t.leadLines + row + 1 + t.marginLines) /
                                     static_cast<uint32_t>(t.totalLines));
}

// First band of a redraw, whose last row is `lastRow`: how long to wait from
// now so the panel has just read past that row. `sinceVsyncUs` is the time
// since the latest vsync interrupt. If the panel passed the row less than
// `slackUs` ago, there is no wait; otherwise the wait runs until it passes
// the row in the next frame, which leaves the most time for the other bands.
inline uint32_t scanoutFirstWaitUs(const ScanoutTiming& t, int lastRow, uint32_t sinceVsyncUs,
                                   uint32_t slackUs) {
  if (t.frameUs == 0) return 0;
  const uint32_t phase = sinceVsyncUs % t.frameUs;
  const uint32_t ready = scanoutRowDoneUs(t, lastRow) % t.frameUs;
  const uint32_t wait = (ready + t.frameUs - phase) % t.frameUs;
  const uint32_t pastBy = (t.frameUs - wait) % t.frameUs;  // How long ago it passed
  return pastBy <= slackUs ? 0 : wait;
}

// The (possibly virtual) vsync time a redraw is timed against, once its
// first band, with last row `lastRow`, is written at `writeUs`.
constexpr uint32_t scanoutReferenceUs(const ScanoutTiming& t, int lastRow, uint32_t writeUs) {
  return writeUs - scanoutRowDoneUs(t, lastRow);
}

// Every later band of the same redraw: how long to wait from `nowUs` so the
// panel has read past its last row `lastRow` in the frame that started at
// `referenceUs`. Zero once it has; a band that comes later than one frame
// cannot be saved any more, and waiting would only make it worse.
inline uint32_t scanoutBandWaitUs(const ScanoutTiming& t, int lastRow, uint32_t referenceUs,
                                  uint32_t nowUs) {
  const uint32_t elapsed = nowUs - referenceUs;
  const uint32_t ready = scanoutRowDoneUs(t, lastRow);
  if (elapsed > ready + t.frameUs) return 0;  // Reference far behind (or clock odd)
  return elapsed < ready ? ready - elapsed : 0;
}
