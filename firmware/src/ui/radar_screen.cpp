#include "radar_screen.h"

#include <string.h>

#include "icons.h"
#include "lv_util.h"
#include "radar_logic.h"
#include "sweep_logic.h"
#include "theme.h"

namespace {

static_assert(kRadarRingCount == theme::kRingCount, "ring count must match the theme");
static_assert(kRadarCenterPx == theme::kCenter, "radar center must match the theme");
static_assert(kRadarRadiusPx == theme::kContentRadius, "radar radius must match the theme");
static_assert(kRadarRadiusPx == theme::kRingRadius[theme::kRingCount - 1],
              "the outer ring must be the range");
static_assert(kRadarIconSizeLabeled == theme::kAircraftIconSize, "icon size must match the theme");
static_assert(kRadarIconSize == theme::kAircraftIconSizeNoLabel, "icon size must match the theme");
static_assert(kRadarCallsignOffsetX == theme::kCallsignOffsetX, "callsign offset must match");
static_assert(kRadarCallsignFlipX == theme::kCallsignFlipX, "callsign flip must match");
static_assert(kRadarMaxLabels == theme::kRadarLabelCount, "label count must match");
static_assert(kRadarMaxLabelsNight == theme::kRadarLabelCountNight, "label count must match");
static_assert(kSweepSecondsDay == theme::kRadarSweepSeconds, "sweep speed must match the theme");
static_assert(kSweepSecondsNight == theme::kRadarSweepSecondsNight, "sweep speed must match");
static_assert(kSweepFanWideDeg == theme::kSweepFanWideDeg, "sweep fan must match the theme");
static_assert(kSweepFanNarrowDeg == theme::kSweepFanNarrowDeg, "sweep fan must match the theme");
static_assert(kSweepFanWideOpaPercent == theme::kSweepFanWideOpaPercent, "sweep fan must match");
static_assert(kSweepFanNarrowOpaPercent == theme::kSweepFanNarrowOpaPercent, "sweep fan must match");
static_assert(theme::kSweepRadius == theme::kContentRadius, "the sweep reaches the outer ring");

constexpr int kLayerCount = static_cast<int>(RadarLayer::EdgeInfo) + 1;

int rangeKm = kRadarDefaultRangeKm;
RadarLabelMode labelMode = RadarLabelMode::Day;
lv_obj_t* layers[kLayerCount] = {};
lv_obj_t* ringLabels[kRadarRingCount] = {};

// Aircraft: a fixed pool of icon objects and callsign labels, created once and
// moved on every update (no objects are created or deleted while running).
struct IconState {
  float headingDeg;
  lv_color_t color;
  int size;
};
Aircraft aircraft[kRadarMaxAircraft] = {};
int aircraftCount = 0;
lv_obj_t* icons[kRadarMaxAircraft] = {};
IconState iconStates[kRadarMaxAircraft] = {};
lv_obj_t* callsigns[kRadarMaxLabels] = {};
char callsignIcao[kRadarMaxLabels][sizeof(Aircraft::icao)] = {};  // Shown by each label

// Sweep: one object that draws the line and fans itself, and a timer that
// turns it. `sweepDeg` is the compass angle of the line as last drawn.
lv_obj_t* sweep = nullptr;
int sweepDeg = 0;
constexpr int kSweepPad = theme::kSweepLineWidth + 1;  // Line width and anti-aliasing

// Which aircraft had a callsign in the last update, and on which side, so
// callsigns stay put while the aircraft move (see radarPlaceAircraft()).
struct LabelMemory {
  char icao[sizeof(Aircraft::icao)];
  bool left;
};
LabelMemory lastLabels[kRadarMaxLabels] = {};
int lastLabelCount = 0;

// "Geen vliegtuigen in bereik": shown when data has arrived but no aircraft
// is on the radar (radarShowsNoAircraft()).
bool hasData = false;
int shownCount = 0;  // Aircraft on the radar after the last update
RadarRangeRequestCallback rangeRequest = nullptr;
lv_obj_t* noAircraftTitle = nullptr;
lv_obj_t* noAircraftSubtitle = nullptr;
lv_obj_t* rangeButton = nullptr;
lv_obj_t* rangeButtonLabel = nullptr;

// The radar is only decoration: nothing on it may take touches away from the
// screen, which handles the swipe gestures.
void passTouches(lv_obj_t* obj) {
  lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(obj, LV_OBJ_FLAG_GESTURE_BUBBLE);
}

// A circle centered on the screen with the given diameter. With a border
// width it is a ring, otherwise a filled dot.
lv_obj_t* createCircle(lv_obj_t* parent, int diameter) {
  lv_obj_t* obj = lv_obj_create(parent);
  lv_obj_remove_style_all(obj);
  lv_obj_set_size(obj, diameter, diameter);
  lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);
  lv_obj_align(obj, LV_ALIGN_CENTER, 0, 0);
  passTouches(obj);
  return obj;
}

lv_obj_t* createRing(lv_obj_t* parent, int radius, int width, uint32_t rgb) {
  // The border is drawn inside the object, so the line is centered on the
  // radius when the object is 2 * radius + width wide.
  lv_obj_t* ring = createCircle(parent, 2 * radius + width);
  lv_obj_set_style_border_width(ring, width, 0);
  lv_obj_set_style_border_color(ring, theme::color(rgb), 0);
  lv_obj_set_style_border_opa(ring, LV_OPA_COVER, 0);
  return ring;
}

// Draws the north arrow: a triangle pointing up that fills its box (minus a
// 1 px margin). Uses the box's current position, so it also moves along
// while the screen slides in or out.
void drawNorthArrow(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = theme::color(theme::kAccent);
  dsc.bg_opa = LV_OPA_COVER;

  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const lv_coord_t left = area.x1 + 1;
  const lv_coord_t top = area.y1 + 1;
  const lv_coord_t right = left + theme::kNorthArrowWidth;
  const lv_coord_t bottom = top + theme::kNorthArrowHeight;
  const lv_point_t points[3] = {
      {static_cast<lv_coord_t>(left + theme::kNorthArrowWidth / 2), top},
      {right, bottom},
      {left, bottom},
  };
  lv_draw_polygon(ctx, &dsc, points, 3);
}

void createNorth(lv_obj_t* parent) {
  lv_obj_t* n = lv_label_create(parent);
  lv_label_set_text(n, "N");
  lv_obj_set_style_text_font(n, theme::kFontNorth, 0);
  lv_obj_set_style_text_color(n, theme::color(theme::kTextWhite), 0);
  lv_obj_align(n, LV_ALIGN_TOP_MID, 0, theme::kNorthLabelTopY);
  passTouches(n);

  // A box around the triangle that draws it in its own draw event.
  lv_obj_t* arrow = lv_obj_create(parent);
  lv_obj_remove_style_all(arrow);
  lv_obj_set_size(arrow, theme::kNorthArrowWidth + 2, theme::kNorthArrowHeight + 2);
  lv_obj_set_pos(arrow, theme::kCenter - theme::kNorthArrowWidth / 2 - 1,
                 theme::kNorthArrowTopY - 1);
  lv_obj_add_event_cb(arrow, drawNorthArrow, LV_EVENT_DRAW_MAIN, nullptr);
  passTouches(arrow);
}

void createHome(lv_obj_t* parent) {
  lv_obj_t* ring = createCircle(parent, theme::kHomeRingSize);
  lv_obj_set_style_border_width(ring, theme::kHomeRingWidth, 0);
  lv_obj_set_style_border_color(ring, theme::color(theme::kAccent), 0);
  lv_obj_set_style_border_opa(ring, LV_OPA_COVER, 0);

  lv_obj_t* dot = createCircle(parent, theme::kHomeDotSize);
  lv_obj_set_style_bg_color(dot, theme::color(theme::kTextWhite), 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
}

// A transparent full-screen container. Created in layer order, so later
// layers are drawn on top of earlier ones.
lv_obj_t* createLayer(lv_obj_t* screen) {
  lv_obj_t* layer = lv_obj_create(screen);
  lv_obj_remove_style_all(layer);
  lv_obj_set_size(layer, theme::kScreenSize, theme::kScreenSize);
  lv_obj_set_pos(layer, 0, 0);
  passTouches(layer);
  return layer;
}

void updateLabels() {
  const bool night = labelMode == RadarLabelMode::Night;
  const lv_color_t text = theme::color(night ? theme::kNightMuted : theme::kMuted);
  const lv_color_t box = theme::color(night ? theme::kNightBackground : theme::kBackground);
  char buf[12];
  for (int i = 0; i < kRadarRingCount; i++) {
    lv_obj_t* label = ringLabels[i];
    if (label == nullptr) continue;
    radarRingLabel(rangeKm, i, buf, sizeof(buf));
    lv_label_set_text(label, buf);
    lv_obj_set_style_text_color(label, text, 0);
    lv_obj_set_style_bg_color(label, box, 0);
    if (radarRingLabelVisible(i, labelMode)) {
      lv_obj_clear_flag(label, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
    }
  }
}

// Ring labels "20", "30" and "40 km": centered on the north axis, just inside
// their own ring, each in a box in the background color (style guide v3).
void createRingLabels(lv_obj_t* parent) {
  for (int i = 1; i < kRadarRingCount; i++) {  // Ring 0 has no label
    lv_obj_t* label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, theme::kFontSmall, 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_bg_opa(label, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(label, theme::kRingLabelRadius, 0);
    lv_obj_set_style_pad_left(label, theme::kRingLabelPadX, 0);
    lv_obj_set_style_pad_right(label, theme::kRingLabelPadX, 0);
    lv_obj_set_style_pad_top(label, theme::kRingLabelPadY, 0);
    lv_obj_set_style_pad_bottom(label, theme::kRingLabelPadY, 0);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, radarRingLabelTopY(theme::kRingRadius[i]));
    passTouches(label);
    ringLabels[i] = label;
  }
  updateLabels();
}

bool sweepNight() { return labelMode == RadarLabelMode::Night; }

// Draws the sweep around the center of its box, so it also moves along while
// the screen slides in or out. In the day: the 30 degree fan, the 12 degree
// fan on top of it and then the line; at night only the line. A fan is an arc
// as wide as its radius, so it is a filled pie slice.
void drawSweep(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const lv_point_t center = {static_cast<lv_coord_t>(area.x1 + kSweepPad + theme::kSweepRadius),
                             static_cast<lv_coord_t>(area.y1 + kSweepPad + theme::kSweepRadius)};
  const bool night = sweepNight();

  if (!night) {
    lv_draw_arc_dsc_t fan;
    lv_draw_arc_dsc_init(&fan);
    fan.color = theme::color(theme::kAccent);
    fan.width = theme::kSweepRadius;
    fan.rounded = 0;
    const int end = sweepLvglAngle(sweepDeg);
    fan.opa = static_cast<lv_opa_t>(sweepOpa(theme::kSweepFanWideOpaPercent));
    lv_draw_arc(ctx, &fan, &center, theme::kSweepRadius,
                static_cast<uint16_t>(sweepWrapDeg(end - theme::kSweepFanWideDeg)),
                static_cast<uint16_t>(end));
    fan.opa = static_cast<lv_opa_t>(sweepOpa(theme::kSweepFanNarrowOpaPercent));
    lv_draw_arc(ctx, &fan, &center, theme::kSweepRadius,
                static_cast<uint16_t>(sweepWrapDeg(end - theme::kSweepFanNarrowDeg)),
                static_cast<uint16_t>(end));
  }

  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.color = theme::color(night ? theme::kNightSweepLine : theme::kAccent);
  line.width = theme::kSweepLineWidth;
  line.opa = LV_OPA_COVER;
  const SweepPoint tip = sweepPoint(center.x, center.y, theme::kSweepRadius, sweepDeg);
  const lv_point_t to = {static_cast<lv_coord_t>(tip.x), static_cast<lv_coord_t>(tip.y)};
  lv_draw_line(ctx, &line, &center, &to);
}

// Redraws the part of the sweep box given in box coordinates (0 is its top
// left corner).
void invalidateSweep(const RadarRect& r) {
  lv_area_t area;
  lv_obj_get_coords(sweep, &area);
  const lv_area_t dirty = {static_cast<lv_coord_t>(area.x1 + r.x1),
                           static_cast<lv_coord_t>(area.y1 + r.y1),
                           static_cast<lv_coord_t>(area.x1 + r.x2),
                           static_cast<lv_coord_t>(area.y1 + r.y2)};
  lv_obj_invalidate_area(sweep, &dirty);
}

// Turns the sweep. The angle comes from the clock, so the speed stays right
// even when a step is late. Only the slice from the tail of the old fan to
// the new line is redrawn, not the whole screen. LVGL skips this when the
// radar screen is not shown.
void sweepTick(lv_timer_t*) {
  if (sweep == nullptr) return;
  const bool night = sweepNight();
  const int next = sweepAngleDeg(lv_tick_get(), sweepPeriodMs(night));
  if (next == sweepDeg) return;
  const int c = kSweepPad + theme::kSweepRadius;
  invalidateSweep(sweepDirtyArea(c, c, theme::kSweepRadius, sweepDeg, next, sweepTrailDeg(night),
                                 kSweepPad));
  sweepDeg = next;
}

void createSweep(lv_obj_t* parent) {
  sweep = lv_obj_create(parent);
  lv_obj_remove_style_all(sweep);
  const int size = 2 * (theme::kSweepRadius + kSweepPad) + 1;
  lv_obj_set_size(sweep, size, size);
  lv_obj_set_pos(sweep, theme::kCenter - theme::kSweepRadius - kSweepPad,
                 theme::kCenter - theme::kSweepRadius - kSweepPad);
  lv_obj_add_event_cb(sweep, drawSweep, LV_EVENT_DRAW_MAIN, nullptr);
  passTouches(sweep);
  sweepDeg = sweepAngleDeg(lv_tick_get(), sweepPeriodMs(sweepNight()));
  lv_timer_create(sweepTick, theme::kSweepFrameMs, nullptr);
}

// Draws the aircraft icon in the middle of its 48 x 48 touch area.
void drawIcon(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  const int i = static_cast<int>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(obj)));
  const IconState& state = iconStates[i];
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  iconDrawAircraft(lv_event_get_draw_ctx(e), (area.x1 + area.x2 + 1) / 2,
                   (area.y1 + area.y2 + 1) / 2, state.size, state.headingDeg, state.color);
}

void createAircraftPool() {
  lv_obj_t* iconLayer = radarLayer(RadarLayer::Aircraft);
  for (int i = 0; i < kRadarMaxAircraft; i++) {
    lv_obj_t* obj = lv_obj_create(iconLayer);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, theme::kMinTouchSize, theme::kMinTouchSize);
    passTouches(obj);
    // A 48 x 48 touch area for the detail card later (#20). Swipes that
    // start on an icon still bubble up to the screen.
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(obj, reinterpret_cast<void*>(static_cast<intptr_t>(i)));
    lv_obj_add_event_cb(obj, drawIcon, LV_EVENT_DRAW_MAIN, nullptr);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    icons[i] = obj;
  }
  lv_obj_t* labelLayer = radarLayer(RadarLayer::Callsigns);
  for (int i = 0; i < kRadarMaxLabels; i++) {
    lv_obj_t* label = lv_label_create(labelLayer);
    lv_obj_set_style_text_font(label, theme::kFontCallsign, 0);
    passTouches(label);
    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
    callsigns[i] = label;
  }
}

// A label centered on the screen at `offsetY` from the center, in a box in
// the background color (see theme::kNoAircraftTitleY).
lv_obj_t* createStatusLabel(lv_obj_t* parent, const lv_font_t* font, int offsetY) {
  lv_obj_t* label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_bg_opa(label, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(label, theme::kRingLabelRadius, 0);
  lv_obj_set_style_pad_hor(label, theme::kNoAircraftTextPadX, 0);
  lv_obj_align(label, LV_ALIGN_CENTER, 0, offsetY);
  passTouches(label);
  lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
  return label;
}

void onRangeButtonClicked(lv_event_t*) {
  const int next = radarNextRangeKm(rangeKm);
  if (rangeRequest != nullptr && next > 0) rangeRequest(next);
}

// The message, the range line and the "Bereik vergroten" pill (style guide,
// buttons: 48 px high, Vlak with a 1 px border in Lijn sterk).
void createNoAircraft(lv_obj_t* parent) {
  noAircraftTitle = createStatusLabel(parent, theme::kFontValue, theme::kNoAircraftTitleY);
  lv_label_set_text(noAircraftTitle, "Geen vliegtuigen in bereik");
  noAircraftSubtitle = createStatusLabel(parent, theme::kFontSmall, theme::kNoAircraftSubtitleY);

  rangeButton = lv_obj_create(parent);
  lv_obj_remove_style_all(rangeButton);
  lv_obj_set_size(rangeButton, LV_SIZE_CONTENT, theme::kButtonHeight);
  lv_obj_set_style_pad_hor(rangeButton, theme::kNoAircraftButtonPadX, 0);
  lv_obj_set_style_radius(rangeButton, theme::kButtonRadius, 0);
  lv_obj_set_style_bg_opa(rangeButton, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(rangeButton, 1, 0);
  lv_obj_add_flag(rangeButton, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(rangeButton, LV_OBJ_FLAG_GESTURE_BUBBLE);  // Swipes still work
  lv_obj_clear_flag(rangeButton, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(rangeButton, LV_ALIGN_CENTER, 0, theme::kNoAircraftButtonY);
  lv_obj_add_event_cb(rangeButton, onRangeButtonClicked, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_flag(rangeButton, LV_OBJ_FLAG_HIDDEN);

  rangeButtonLabel = lv_label_create(rangeButton);
  lv_obj_set_style_text_font(rangeButtonLabel, theme::kFontButton, 0);
  lv_label_set_text(rangeButtonLabel, "Bereik vergroten");
  lv_obj_center(rangeButtonLabel);
  passTouches(rangeButtonLabel);
}

// Shows or hides the message for the current data, range and mode.
void updateNoAircraft() {
  if (noAircraftTitle == nullptr) return;  // Not created yet
  const bool shown = radarShowsNoAircraft(hasData, shownCount);
  const bool canGrow = rangeRequest != nullptr && radarNextRangeKm(rangeKm) > 0;
  ui::setHidden(noAircraftTitle, !shown);
  ui::setHidden(noAircraftSubtitle, !shown);
  ui::setHidden(rangeButton, !shown || !canGrow);
  if (!shown) return;

  const bool night = labelMode == RadarLabelMode::Night;
  const lv_color_t box = theme::color(night ? theme::kNightBackground : theme::kBackground);
  char buf[32];
  radarNoAircraftSubtitle(rangeKm, buf, sizeof(buf));
  ui::setText(noAircraftSubtitle, buf);
  ui::setTextColor(noAircraftTitle, theme::color(night ? theme::kNightText : theme::kTextWhite));
  ui::setTextColor(noAircraftSubtitle, theme::color(night ? theme::kNightMuted : theme::kMuted));
  ui::setTextColor(rangeButtonLabel, theme::color(night ? theme::kNightText : theme::kText));
  lv_obj_set_style_bg_color(noAircraftTitle, box, 0);
  lv_obj_set_style_bg_color(noAircraftSubtitle, box, 0);
  lv_obj_set_style_bg_color(rangeButton,
                            theme::color(night ? theme::kNightBackground : theme::kSurface), 0);
  lv_obj_set_style_bg_color(rangeButton,
                            theme::color(night ? theme::kNightRing : theme::kSurface2),
                            LV_STATE_PRESSED);
  lv_obj_set_style_border_color(rangeButton,
                                theme::color(night ? theme::kNightRing : theme::kLineStrong), 0);
}

// Icon object for the i-th aircraft on the radar (nearest first). The pool is
// filled from the back, so nearer aircraft are drawn on top of farther ones
// and win a tap where two 48 x 48 touch areas overlap.
lv_obj_t* iconFor(int i) { return icons[kRadarMaxAircraft - 1 - i]; }
IconState& iconStateFor(int i) { return iconStates[kRadarMaxAircraft - 1 - i]; }

void updateAircraft() {
  if (icons[0] == nullptr) return;  // Not created yet
  const bool night = labelMode == RadarLabelMode::Night;
  const lv_font_t* font = theme::kFontCallsign;

  static int widths[kRadarMaxAircraft];
  for (int i = 0; i < aircraftCount; i++) {
    lv_point_t size;
    lv_txt_get_size(&size, aircraft[i].callsign, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    widths[i] = size.x;
  }
  // Callsigns may not cover the ring labels or the home point.
  RadarRect obstacles[kRadarRingCount + 1];
  int obstacleCount = radarRingLabelAreas(obstacles, kRadarRingCount);
  obstacles[obstacleCount++] = radarIconRect(theme::kCenter, theme::kCenter, theme::kHomeRingSize);

  static signed char hints[kRadarMaxAircraft];
  for (int i = 0; i < aircraftCount; i++) {
    hints[i] = kRadarNoHint;
    if (aircraft[i].icao[0] == '\0') continue;
    for (int k = 0; k < lastLabelCount; k++) {
      if (strcmp(aircraft[i].icao, lastLabels[k].icao) == 0) {
        hints[i] = lastLabels[k].left ? kRadarHintLeft : kRadarHintRight;
      }
    }
  }

  // At most 4 callsigns by day and 3 at night (radarPlaceAircraft()).
  static RadarBlip blips[kRadarMaxAircraft];
  const int n = radarPlaceAircraft(aircraft, aircraftCount, rangeKm,
                                   night ? kRadarMaxLabelsNight : kRadarMaxLabels, night,
                                   widths, lv_font_get_line_height(font), obstacles,
                                   obstacleCount, hints, blips, kRadarMaxAircraft);
  shownCount = n;
  updateNoAircraft();
  lastLabelCount = 0;
  for (int i = 0; i < n && lastLabelCount < kRadarMaxLabels; i++) {
    if (!blips[i].labeled) continue;
    LabelMemory& m = lastLabels[lastLabelCount++];
    memcpy(m.icao, aircraft[blips[i].index].icao, sizeof(m.icao));
    m.left = blips[i].labelLeft;
  }

  // Icons. Only what changed is redrawn: LVGL already redraws a moved object,
  // so an icon is only invalidated when it turned, changed color or size.
  const int half = theme::kMinTouchSize / 2;
  for (int i = 0; i < kRadarMaxAircraft; i++) {
    lv_obj_t* obj = iconFor(i);
    if (i >= n) {
      ui::setHidden(obj, true);
      continue;
    }
    const RadarBlip& b = blips[i];
    const Aircraft& a = aircraft[b.index];
    IconState& state = iconStateFor(i);
    const IconState next = {static_cast<float>(a.trackDeg), theme::aircraftColor(a, night),
                            b.iconSize};
    const bool changed = next.headingDeg != state.headingDeg ||
                         next.color.full != state.color.full || next.size != state.size;
    state = next;
    lv_obj_set_pos(obj, b.x - half, b.y - half);
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) {
      ui::setHidden(obj, false);  // Showing it draws it
    } else if (changed) {
      lv_obj_invalidate(obj);
    }
  }

  // Callsigns. Each one keeps its label object between updates
  // (radarAssignLabelSlots()), so an unchanged callsign is not touched.
  const char* wanted[kRadarMaxLabels];
  int wantedBlip[kRadarMaxLabels];
  int wantedCount = 0;
  for (int i = 0; i < n && wantedCount < kRadarMaxLabels; i++) {
    if (!blips[i].labeled) continue;
    wantedBlip[wantedCount] = i;
    wanted[wantedCount++] = aircraft[blips[i].index].icao;
  }
  const char* slotIcao[kRadarMaxLabels];
  for (int k = 0; k < kRadarMaxLabels; k++) slotIcao[k] = callsignIcao[k];
  int slotOf[kRadarMaxLabels];
  radarAssignLabelSlots(slotIcao, kRadarMaxLabels, wanted, wantedCount, slotOf);

  bool slotUsed[kRadarMaxLabels] = {};
  const lv_color_t textColor = theme::color(night ? theme::kNightText : theme::kText);
  for (int j = 0; j < wantedCount; j++) {
    const int k = slotOf[j];
    if (k < 0) continue;
    const RadarBlip& b = blips[wantedBlip[j]];
    const Aircraft& a = aircraft[b.index];
    lv_obj_t* label = callsigns[k];
    slotUsed[k] = true;
    memcpy(callsignIcao[k], a.icao, sizeof(callsignIcao[k]));
    ui::setText(label, a.callsign);
    ui::setTextColor(label, textColor);
    lv_obj_set_pos(label, b.label.x1, b.label.y1);
    ui::setHidden(label, false);
  }
  for (int k = 0; k < kRadarMaxLabels; k++) {
    if (slotUsed[k]) continue;
    callsignIcao[k][0] = '\0';
    ui::setHidden(callsigns[k], true);
  }
}

}  // namespace

void radarCreate(lv_obj_t* screen) {
  for (int i = 0; i < kLayerCount; i++) layers[i] = createLayer(screen);

  lv_obj_t* rings = radarLayer(RadarLayer::Rings);
  for (int i = 0; i < kRadarRingCount; i++) {
    const bool outer = i == kRadarRingCount - 1;
    createRing(rings, theme::kRingRadius[i],
               outer ? theme::kRingWidthOuter : theme::kRingWidthInner, theme::kLineStrong);
  }
  createHome(rings);
  createSweep(radarLayer(RadarLayer::Sweep));
  createRingLabels(radarLayer(RadarLayer::RingLabels));
  createNorth(radarLayer(RadarLayer::EdgeInfo));
  createNoAircraft(radarLayer(RadarLayer::EdgeInfo));
  createAircraftPool();
  updateAircraft();
}

lv_obj_t* radarLayer(RadarLayer layer) { return layers[static_cast<int>(layer)]; }

void radarSetRange(int km) {
  rangeKm = km;
  updateLabels();
  updateAircraft();  // Also updates the "no aircraft" message
}

void radarSetLabelMode(RadarLabelMode mode) {
  labelMode = mode;
  if (sweep != nullptr) lv_obj_invalidate(sweep);  // Fans on or off, other color
  updateLabels();
  updateAircraft();
}

void radarSetAircraft(const Aircraft* list, int count) {
  aircraftCount = count < 0 ? 0 : (count > kRadarMaxAircraft ? kRadarMaxAircraft : count);
  for (int i = 0; i < aircraftCount; i++) aircraft[i] = list[i];
  updateAircraft();
}

void radarSetHasData(bool value) {
  hasData = value;
  updateNoAircraft();
}

void radarOnRangeRequest(RadarRangeRequestCallback callback) {
  rangeRequest = callback;
  updateNoAircraft();
}

int radarRingLabelAreas(RadarRect* out, int max) {
  int count = 0;
  for (int i = 0; i < kRadarRingCount && count < max; i++) {
    lv_obj_t* label = ringLabels[i];
    if (label == nullptr || lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN)) continue;
    lv_obj_update_layout(label);
    lv_area_t area;
    lv_obj_get_coords(label, &area);
    out[count++] = {area.x1, area.y1, area.x2, area.y2};
  }
  return count;
}
