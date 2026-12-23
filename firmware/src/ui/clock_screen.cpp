#include "clock_screen.h"

#include <math.h>
#include "icons.h"
#include "lv_util.h"
#include "navigation.h"
#include "theme.h"

namespace {

lv_obj_t* arc = nullptr;
lv_obj_t* profileRow = nullptr;
lv_obj_t* profileLabel = nullptr;
lv_obj_t* timeLabel = nullptr;
lv_obj_t* dateLabel = nullptr;
lv_obj_t* nearbyLabel = nullptr;
uint32_t pinShownAt = 0;  // lv_tick_get() of the last long press, 0 if none

using ui::setHidden;
using ui::setText;
using ui::setTextColor;

// 60 minute ticks inside the seconds arc, longer and lighter every 5 minutes.
void onDrawTicks(lv_event_t* e) {
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  lv_draw_line_dsc_t dsc;
  lv_draw_line_dsc_init(&dsc);
  dsc.width = theme::kClockTickWidth;
  for (int i = 0; i < 60; i++) {
    const bool hour = i % 5 == 0;
    dsc.color = theme::color(hour ? theme::kMuted : theme::kLineStrong);
    const float inner = static_cast<float>(
        theme::kClockTickOuterRadius -
        (hour ? theme::kClockTickLengthHour : theme::kClockTickLengthMinute));
    const float outer = static_cast<float>(theme::kClockTickOuterRadius);
    const float a = i * 6.0f * 3.14159265f / 180.0f;
    const float s = sinf(a);
    const float c = cosf(a);
    const lv_point_t p1 = {static_cast<lv_coord_t>(lroundf(theme::kCenter + inner * s)),
                           static_cast<lv_coord_t>(lroundf(theme::kCenter - inner * c))};
    const lv_point_t p2 = {static_cast<lv_coord_t>(lroundf(theme::kCenter + outer * s)),
                           static_cast<lv_coord_t>(lroundf(theme::kCenter - outer * c))};
    lv_draw_line(ctx, &dsc, &p1, &p2);
  }
}

void onNearbyClicked(lv_event_t*) { navGoTo(Screen::Radar); }

// Long press anywhere on the clock: show the PIN of the web page, or hide it
// again when it is already showing.
void onLongPressed(lv_event_t*) {
  const uint32_t now = lv_tick_get();
  const bool showing = pinShownAt != 0 && now - pinShownAt < clocklogic::kPinShowMs;
  pinShownAt = showing ? 0 : (now != 0 ? now : 1);
}

lv_obj_t* createLabel(lv_obj_t* parent, const lv_font_t* font, uint32_t rgb) {
  lv_obj_t* label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, theme::color(rgb), 0);
  lv_label_set_text(label, "");
  return label;
}

// Row without background that lays out an icon and a label side by side.
lv_obj_t* createRow(lv_obj_t* parent) {
  lv_obj_t* row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, theme::kIconGap, 0);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  return row;
}

void createArc(lv_obj_t* screen) {
  arc = lv_arc_create(screen);
  lv_obj_remove_style_all(arc);
  const int size = 2 * theme::kClockArcRadius + theme::kClockArcWidth;
  lv_obj_set_size(arc, size, size);
  lv_obj_center(arc);
  lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  lv_arc_set_rotation(arc, 270);  // 0 at the top
  lv_arc_set_bg_angles(arc, 0, 360);
  lv_arc_set_range(arc, 0, 60);
  lv_arc_set_value(arc, 0);
  lv_obj_set_style_arc_width(arc, theme::kClockArcWidth, LV_PART_MAIN);
  lv_obj_set_style_arc_color(arc, theme::color(theme::kSurface2), LV_PART_MAIN);
  lv_obj_set_style_arc_rounded(arc, false, LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, theme::kClockArcWidth, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, theme::color(theme::kAccent), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc, false, LV_PART_INDICATOR);
}

void createNearbyButton(lv_obj_t* screen) {
  lv_obj_t* button = lv_obj_create(screen);
  lv_obj_remove_style_all(button);
  lv_obj_set_size(button, LV_SIZE_CONTENT, theme::kButtonHeight);
  lv_obj_set_style_pad_hor(button, theme::kClockButtonPadX, 0);
  lv_obj_set_style_radius(button, theme::kButtonRadius, 0);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(button, theme::color(theme::kSurface), 0);
  lv_obj_set_style_bg_color(button, theme::color(theme::kSurface2), LV_STATE_PRESSED);
  lv_obj_set_style_border_width(button, 1, 0);
  lv_obj_set_style_border_color(button, theme::color(theme::kLineStrong), 0);
  lv_obj_set_flex_flow(button, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(button, theme::kIconGap, 0);
  lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(button, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(button, LV_ALIGN_CENTER, 0, theme::kClockButtonY);
  lv_obj_add_event_cb(button, onNearbyClicked, LV_EVENT_CLICKED, nullptr);

  iconAircraftCreate(button, theme::kIconSize, 90.0f, theme::color(theme::kAccent));
  nearbyLabel = createLabel(button, theme::kFontButton, theme::kText);
}

}  // namespace

void clockScreenCreate(lv_obj_t* screen) {
  lv_obj_t* ticks = lv_obj_create(screen);
  lv_obj_remove_style_all(ticks);
  lv_obj_set_size(ticks, theme::kScreenSize, theme::kScreenSize);
  lv_obj_clear_flag(ticks, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ticks, onDrawTicks, LV_EVENT_DRAW_MAIN, nullptr);

  createArc(screen);

  profileRow = createRow(screen);
  iconHomeCreate(profileRow, theme::kIconSize, theme::color(theme::kMuted));
  profileLabel = createLabel(profileRow, theme::kFontCallsign, theme::kMuted);
  lv_obj_align(profileRow, LV_ALIGN_CENTER, 0, theme::kClockProfileY);

  timeLabel = createLabel(screen, theme::kFontClock, theme::kTextWhite);
  lv_obj_align(timeLabel, LV_ALIGN_CENTER, 0, theme::kClockTimeY);

  dateLabel = createLabel(screen, theme::kFontDate, theme::kText2);
  lv_obj_align(dateLabel, LV_ALIGN_CENTER, 0, theme::kClockDateY);

  createNearbyButton(screen);
  lv_obj_add_event_cb(screen, onLongPressed, LV_EVENT_LONG_PRESSED, nullptr);

  clockScreenUpdate(ClockData());
}

void clockScreenUpdate(const ClockData& data) {
  if (timeLabel == nullptr) return;
  char text[48];

  // Unknown time: "--:--" and the waiting text in the muted color.
  clocklogic::formatTime(data, text, sizeof(text));
  setText(timeLabel, text);
  setTextColor(timeLabel, theme::color(data.timeValid ? theme::kTextWhite : theme::kMuted));
  if (clocklogic::pinVisible(data, pinShownAt, lv_tick_get())) {
    clocklogic::formatPin(data, text, sizeof(text));
    setText(dateLabel, text);
    setTextColor(dateLabel, theme::color(theme::kText2));
  } else {
    pinShownAt = 0;
    clocklogic::formatDate(data, text, sizeof(text));
    setText(dateLabel, text);
    setTextColor(dateLabel, theme::color(data.timeValid ? theme::kText2 : theme::kMuted));
  }
  clocklogic::formatNearby(data, text, sizeof(text));
  setText(nearbyLabel, text);

  const char* name = data.profileName != nullptr ? data.profileName : "";
  setText(profileLabel, name);
  setHidden(profileRow, name[0] == '\0');

  // Changes once per second at most, so the arc redraws once per second.
  const int value = clocklogic::secondsArcValue(data);
  if (lv_arc_get_value(arc) != value) lv_arc_set_value(arc, value);
}
