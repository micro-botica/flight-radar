#pragma once

// Small setters for screens that refresh every main loop iteration. LVGL
// redraws an object whenever its text, a style or the hidden flag is set,
// even when the new value equals the old one. These helpers only touch the
// object when the value really changes, so an unchanged screen stays still.

#include <lvgl.h>
#include <string.h>

namespace ui {

inline void setText(lv_obj_t* label, const char* text) {
  if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

inline void setTextColor(lv_obj_t* obj, lv_color_t color) {
  if (lv_obj_get_style_text_color(obj, LV_PART_MAIN).full == color.full) return;
  lv_obj_set_style_text_color(obj, color, LV_PART_MAIN);
}

inline void setHidden(lv_obj_t* obj, bool hidden) {
  if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) == hidden) return;
  if (hidden) {
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }
}

}  // namespace ui
