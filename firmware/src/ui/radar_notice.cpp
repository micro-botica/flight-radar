#include "radar_notice.h"

#include "icons.h"
#include "lv_util.h"
#include "radar_notice_logic.h"
#include "theme.h"

namespace {

static_assert(kRadarSearchLineHalf * 2 == theme::kNoticeSearchLineWidth,
              "the 7f line must match the theme");

void (*buttonCallback)() = nullptr;

lv_obj_t* panel = nullptr;
lv_obj_t* title = nullptr;
lv_obj_t* warningIcon = nullptr;
lv_obj_t* line = nullptr;
lv_obj_t* button = nullptr;
lv_obj_t* buttonLabel = nullptr;
lv_obj_t* search = nullptr;

// What is applied now, so colors and positions are only set when they change.
bool shown = false;
bool night = false;
int appliedNight = -1;
int appliedWarning = -1;
int appliedButton = -1;
int appliedButtonWidth = -1;
int searchStep = -1;  // Step of the 7f aircraft as last drawn

// The box of the 7f line is wider than the line, so the aircraft at the ends
// (22 px, 4 px outline) and the anti-aliasing stay inside it.
constexpr int kSearchBoxWidth = theme::kNoticeSearchLineWidth + 2 * 16;
constexpr int kSearchBoxHeight = theme::kNoticeSearchIconSize + 8;

// Nothing in the notice may take a swipe away from the screen.
void passTouches(lv_obj_t* obj) {
  lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(obj, LV_OBJ_FLAG_GESTURE_BUBBLE);
}

lv_obj_t* createLabel(lv_obj_t* parent, const lv_font_t* font, int y) {
  lv_obj_t* label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(label, "");
  lv_obj_align(label, LV_ALIGN_CENTER, 0, y);
  passTouches(label);
  lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
  return label;
}

lv_color_t backgroundColor() {
  return theme::color(night ? theme::kNightBackground : theme::kBackground);
}

lv_color_t warningColor() {
  return theme::color(night ? theme::kNoticeWarningNight : theme::kWarning);
}

// 7g: a triangle outline with an exclamation mark, in Let op, 22 px, 2 px
// lines.
void drawWarning(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const lv_coord_t x = area.x1;
  const lv_coord_t y = area.y1;
  const lv_coord_t size = theme::kNoticeWarningIconSize;
  const lv_coord_t cx = static_cast<lv_coord_t>(x + size / 2);

  lv_draw_line_dsc_t dsc;
  lv_draw_line_dsc_init(&dsc);
  dsc.color = warningColor();
  dsc.width = theme::kNoticeWarningLineWidth;
  dsc.round_start = 1;
  dsc.round_end = 1;
  const lv_point_t top = {cx, static_cast<lv_coord_t>(y + 2)};
  const lv_point_t left = {static_cast<lv_coord_t>(x + 1), static_cast<lv_coord_t>(y + size - 3)};
  const lv_point_t right = {static_cast<lv_coord_t>(x + size - 1),
                            static_cast<lv_coord_t>(y + size - 3)};
  lv_draw_line(ctx, &dsc, &top, &left);
  lv_draw_line(ctx, &dsc, &left, &right);
  lv_draw_line(ctx, &dsc, &right, &top);
  const lv_point_t markTop = {cx, static_cast<lv_coord_t>(y + 8)};
  const lv_point_t markBottom = {cx, static_cast<lv_coord_t>(y + 13)};
  lv_draw_line(ctx, &dsc, &markTop, &markBottom);

  lv_draw_rect_dsc_t dot;
  lv_draw_rect_dsc_init(&dot);
  dot.bg_color = dsc.color;
  dot.bg_opa = LV_OPA_COVER;
  dot.radius = LV_RADIUS_CIRCLE;
  const lv_area_t d = {static_cast<lv_coord_t>(cx - 1), static_cast<lv_coord_t>(y + 16),
                       static_cast<lv_coord_t>(cx), static_cast<lv_coord_t>(y + 17)};
  lv_draw_rect(ctx, &dot, &d);
}

void fillRect(lv_draw_ctx_t* ctx, lv_coord_t x1, lv_coord_t y1, lv_coord_t x2, lv_coord_t y2,
              lv_color_t color) {
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = color;
  dsc.bg_opa = LV_OPA_COVER;
  const lv_area_t a = {x1, y1, x2, y2};
  lv_draw_rect(ctx, &dsc, &a);
}

// 7f: the line, the tail and the aircraft at the current step. The aircraft
// gets an outline in the background color, so the line stops short of it.
void drawSearch(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const lv_coord_t cx = static_cast<lv_coord_t>((area.x1 + area.x2 + 1) / 2);
  const lv_coord_t cy = static_cast<lv_coord_t>((area.y1 + area.y2 + 1) / 2);
  const lv_coord_t top = static_cast<lv_coord_t>(cy - theme::kNoticeSearchLineHeight / 2);
  const lv_coord_t bottom = static_cast<lv_coord_t>(top + theme::kNoticeSearchLineHeight - 1);

  fillRect(ctx, static_cast<lv_coord_t>(cx - kRadarSearchLineHalf), top,
           static_cast<lv_coord_t>(cx + kRadarSearchLineHalf - 1), bottom,
           theme::color(night ? theme::kNoticeSearchLineNight : theme::kLine));

  if (!radarSearchPlaneVisible(searchStep)) return;
  const int planeX = radarSearchPlaneX(searchStep);
  const uint32_t* tail = night ? theme::kNoticeTailNight : theme::kNoticeTailDay;
  for (int i = 0; i < kRadarSearchTailCount; i++) {
    if (!radarSearchTailVisible(planeX, i)) continue;
    const int left = radarSearchTailLeft(planeX, i);
    fillRect(ctx, static_cast<lv_coord_t>(cx + left), top,
             static_cast<lv_coord_t>(cx + left + kRadarSearchTailLength - 1), bottom,
             theme::color(tail[i]));
  }
  const lv_coord_t px = static_cast<lv_coord_t>(cx + planeX);
  iconDrawAircraft(ctx, px, cy, theme::kNoticeSearchIconSize + 4, 90.0f, backgroundColor());
  iconDrawAircraft(ctx, px, cy, theme::kNoticeSearchIconSize, 90.0f,
                   theme::color(night ? theme::kNightText : theme::kText));
}

// Redraws the strip around the aircraft (with its tail and outline) at `step`.
void invalidateSearchStep(int step) {
  if (!radarSearchPlaneVisible(step)) return;
  lv_area_t area;
  lv_obj_get_coords(search, &area);
  const int cx = (area.x1 + area.x2 + 1) / 2;
  const int planeX = radarSearchPlaneX(step);
  const int half = (theme::kNoticeSearchIconSize + 4) / 2 + 1;
  int left = cx + radarSearchTailLeft(planeX, kRadarSearchTailCount - 1);
  if (left > cx + planeX - half) left = cx + planeX - half;
  const lv_area_t dirty = {static_cast<lv_coord_t>(left), area.y1,
                           static_cast<lv_coord_t>(cx + planeX + half), area.y2};
  lv_obj_invalidate_area(search, &dirty);
}

void onButtonClicked(lv_event_t*) {
  if (buttonCallback != nullptr) buttonCallback();
}

void applyColors(bool warning, RadarNoticeButton buttonState) {
  const bool colorsChanged = appliedNight != static_cast<int>(night);
  if (colorsChanged) {
    lv_obj_set_style_bg_color(panel, backgroundColor(), 0);
    lv_obj_set_style_bg_color(button, theme::color(night ? theme::kNightBackground : theme::kSurface),
                              0);
    lv_obj_set_style_bg_color(button, theme::color(night ? theme::kNightRing : theme::kSurface2),
                              LV_STATE_PRESSED);
    lv_obj_set_style_border_color(
        button, theme::color(night ? theme::kNoticeButtonBorderNight : theme::kLineStrong), 0);
    ui::setTextColor(line, theme::color(night ? theme::kNightMuted : theme::kMuted));
    lv_obj_invalidate(warningIcon);
    lv_obj_invalidate(search);
  }
  if (colorsChanged || appliedWarning != static_cast<int>(warning)) {
    ui::setTextColor(title, warning ? warningColor()
                                    : theme::color(night ? theme::kNightText : theme::kTextWhite));
    lv_obj_align(title, LV_ALIGN_CENTER, warning ? theme::kNoticeWarningTitleX : 0,
                 theme::kNoticeTitleY);
  }
  if (colorsChanged || appliedButton != static_cast<int>(buttonState)) {
    const bool disabled = buttonState == RadarNoticeButton::Disabled;
    ui::setTextColor(buttonLabel,
                     disabled ? theme::color(night ? theme::kNoticeButtonDisabledNight
                                                   : theme::kMuted)
                              : theme::color(night ? theme::kNightText : theme::kText));
    if (disabled) {
      lv_obj_clear_flag(button, LV_OBJ_FLAG_CLICKABLE);
    } else {
      lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    }
  }
  appliedNight = night;
  appliedWarning = warning;
  appliedButton = static_cast<int>(buttonState);
}

}  // namespace

void radarNoticeCreate(lv_obj_t* parent, void (*onButton)()) {
  buttonCallback = onButton;

  panel = lv_obj_create(parent);
  lv_obj_remove_style_all(panel);
  lv_obj_set_size(panel, theme::kNoticePanelWidth, theme::kNoticePanelHeight);
  lv_obj_set_style_radius(panel, theme::kNoticePanelRadius, 0);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
  lv_obj_align(panel, LV_ALIGN_CENTER, 0, theme::kNoticePanelY);
  passTouches(panel);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);

  title = createLabel(parent, theme::kFontValue, theme::kNoticeTitleY);
  line = createLabel(parent, theme::kFontSmall, theme::kNoticeLineY);

  warningIcon = lv_obj_create(parent);
  lv_obj_remove_style_all(warningIcon);
  lv_obj_set_size(warningIcon, theme::kNoticeWarningIconSize, theme::kNoticeWarningIconSize);
  lv_obj_align(warningIcon, LV_ALIGN_CENTER, theme::kNoticeWarningIconX, theme::kNoticeTitleY);
  lv_obj_add_event_cb(warningIcon, drawWarning, LV_EVENT_DRAW_MAIN, nullptr);
  passTouches(warningIcon);
  lv_obj_add_flag(warningIcon, LV_OBJ_FLAG_HIDDEN);

  // Pill button (style guide: 48 px high, Vlak with a 2 px border).
  button = lv_obj_create(parent);
  lv_obj_remove_style_all(button);
  lv_obj_set_size(button, theme::kNoticeButtonWidthNoAircraft, theme::kButtonHeight);
  lv_obj_set_style_radius(button, theme::kButtonRadius, 0);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(button, theme::kNoticeButtonBorder, 0);
  lv_obj_set_style_border_opa(button, LV_OPA_COVER, 0);
  lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(button, LV_OBJ_FLAG_GESTURE_BUBBLE);  // Swipes still work
  lv_obj_clear_flag(button, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(button, LV_ALIGN_CENTER, 0, theme::kNoticeButtonY);
  lv_obj_add_event_cb(button, onButtonClicked, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_flag(button, LV_OBJ_FLAG_HIDDEN);

  buttonLabel = lv_label_create(button);
  lv_obj_set_style_text_font(buttonLabel, theme::kFontButton, 0);
  lv_label_set_text(buttonLabel, "");
  lv_obj_center(buttonLabel);
  passTouches(buttonLabel);

  search = lv_obj_create(parent);
  lv_obj_remove_style_all(search);
  lv_obj_set_size(search, kSearchBoxWidth, kSearchBoxHeight);
  lv_obj_align(search, LV_ALIGN_CENTER, 0, theme::kNoticeSearchY);
  lv_obj_add_event_cb(search, drawSearch, LV_EVENT_DRAW_MAIN, nullptr);
  passTouches(search);
  lv_obj_add_flag(search, LV_OBJ_FLAG_HIDDEN);
}

void radarNoticeShow(const RadarNoticeContent* content, bool isNight) {
  if (panel == nullptr) return;  // Not created yet
  shown = content != nullptr;
  ui::setHidden(panel, !shown);
  ui::setHidden(title, !shown);
  ui::setHidden(line, !shown);
  if (!shown) {
    ui::setHidden(warningIcon, true);
    ui::setHidden(button, true);
    ui::setHidden(search, true);
    searchStep = -1;
    return;
  }

  night = isNight;
  applyColors(content->warning, content->button);
  ui::setText(title, content->title);
  ui::setText(line, content->line);
  ui::setHidden(warningIcon, !content->warning);

  const bool hasButton = !content->searching && content->button != RadarNoticeButton::None;
  if (hasButton) {
    if (appliedButtonWidth != content->buttonWidth) {
      lv_obj_set_width(button, content->buttonWidth);
      appliedButtonWidth = content->buttonWidth;
    }
    ui::setText(buttonLabel, content->buttonText);
  }
  ui::setHidden(button, !hasButton);

  if (!content->searching) searchStep = -1;
  ui::setHidden(search, !content->searching);
  if (content->searching) radarNoticeTick(lv_tick_get());
}

void radarNoticeTick(uint32_t nowMs) {
  if (search == nullptr || lv_obj_has_flag(search, LV_OBJ_FLAG_HIDDEN)) return;
  const int step = radarSearchStep(nowMs, night);
  if (step == searchStep) return;
  invalidateSearchStep(searchStep);
  searchStep = step;
  invalidateSearchStep(searchStep);
}
