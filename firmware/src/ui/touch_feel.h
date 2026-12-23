#pragma once

// Touch settings shared by the board (display.cpp) and the simulator, so the
// browser preview scrolls with the same feel as the board.

#include <lvgl.h>

namespace ui {

// How fast a list glides to a stop after a flick. After the finger lifts,
// LVGL keeps scrolling by the last finger speed and lowers that speed by this
// percentage on every input read (LV_INDEV_DEF_READ_PERIOD, 30 ms in
// lv_conf.h, the same as the screen refresh period, so every glide step is
// drawn). LVGL's default of 10 % loses half the speed in about 200 ms, which
// feels like a sudden brake. 5 % halves it in about 400 ms: a fast flick
// glides about 1.3 s instead of 0.8 s and slows down evenly, close to a phone
// (iOS loses about 6 % per 30 ms). Lists without elastic overscroll still
// stop dead at the first and last row. Page swipes and taps do not use this value: they are gestures and
// clicks, and no screen uses scroll snapping.
constexpr lv_coord_t kScrollThrowPercent = 5;

inline void applyTouchFeel(lv_indev_drv_t* drv) {
  drv->scroll_throw = kScrollThrowPercent;
}

}  // namespace ui
