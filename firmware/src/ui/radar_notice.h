#pragma once

#include <lvgl.h>

// One notice on the radar, under the home point (style guide v5, "Meldingen
// op de radar"). The three notices 7d "Geen vliegtuigen in bereik", 7f
// "Vliegtuigen zoeken" and 7g "Geen gegevens" use this same component: a
// panel of 280 x 122 px in the background color over the rings and the
// sweep, a title, a second line, and below that either a button or the line
// with the moving aircraft of 7f. Which notice shows when is decided by the
// radar with radar_notice_logic.h; this file only draws.

enum class RadarNoticeButton {
  None,
  Enabled,
  Disabled,  // Shown but not tappable, text in the disabled color (7g during a retry)
};

struct RadarNoticeContent {
  const char* title = "";
  bool warning = false;  // 7g: title in Let op with a warning triangle in front
  const char* line = "";
  bool searching = false;  // 7f: the line with the moving aircraft instead of a button
  RadarNoticeButton button = RadarNoticeButton::None;
  const char* buttonText = "";
  int buttonWidth = 0;
};

// Creates the (hidden) notice on `parent`, a full-screen radar layer. A tap on
// the button calls `onButton`; the radar knows which notice is showing.
void radarNoticeCreate(lv_obj_t* parent, void (*onButton)());

// Shows `content`, or hides the notice with nullptr. Only what changed is
// redrawn, so it is cheap to call on every update.
void radarNoticeShow(const RadarNoticeContent* content, bool night);

// Moves the aircraft of 7f to its position for `nowMs`. Only redraws the
// small strip around the aircraft, and nothing when the step did not change
// or 7f is not showing.
void radarNoticeTick(uint32_t nowMs);
