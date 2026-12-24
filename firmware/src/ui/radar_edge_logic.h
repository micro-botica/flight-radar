#pragma once

// Pure rules for the edge info on the radar (style guide, "Radarscherm"): the
// aircraft count top left and the time top right, each centered in a box of
// 60 x 24 px. Free of LVGL so it can be tested on a PC.

#include <stddef.h>
#include <stdio.h>

constexpr int kRadarCountMax = 99;  // Higher counts show as "99+", so the box never overflows

// Text of the aircraft count: the number of aircraft on the radar, "99+"
// above kRadarCountMax, or nothing while it is not known (radarCountKnown()):
// then only the icon shows, in Gedempt (style guide v5). A 0 really means
// that nothing flies.
inline void radarFormatCount(bool known, int count, char* out, size_t size) {
  if (size == 0) return;
  if (!known || count < 0) {
    out[0] = '\0';
  } else if (count > kRadarCountMax) {
    snprintf(out, size, "%d+", kRadarCountMax);
  } else {
    snprintf(out, size, "%d", count);
  }
}

// Where the icon and the text go inside a corner box, in px from the left of
// the box. The icon, the gap and the text are centered together as one row.
// With `textWidth` 0 (the moon at night) only the icon is centered.
struct RadarCornerLayout {
  int iconX;
  int textX;
};

constexpr RadarCornerLayout radarCornerLayout(int boxWidth, int iconSize, int gap,
                                              int textWidth) {
  return textWidth > 0
             ? RadarCornerLayout{(boxWidth - iconSize - gap - textWidth) / 2,
                                 (boxWidth - iconSize - gap - textWidth) / 2 + iconSize + gap}
             : RadarCornerLayout{(boxWidth - iconSize) / 2, (boxWidth - iconSize) / 2};
}

// Top y of something `height` px high, centered vertically in a box that
// starts at `boxY` and is `boxHeight` px high. Used for the text line and the
// icon, so both sit on the middle of the box.
constexpr int radarCornerTop(int boxY, int boxHeight, int height) {
  return boxY + (boxHeight - height) / 2;
}
