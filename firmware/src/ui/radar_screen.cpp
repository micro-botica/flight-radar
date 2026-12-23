#include "radar_screen.h"

#include <stdio.h>
#include <string.h>

#include "icons.h"
#include "lv_util.h"
#include "radar_edge_logic.h"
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

// "Locatie geschat" (#71): the pill, the home point in Let op and the notice
// card. The card shows for kRadarLocationNoticeMs (radarShowsLocationNotice()).
bool estimated = false;
uint32_t noticeShownAtMs = 0;
char noticeTitleText[48] = "";
lv_obj_t* homeRing = nullptr;
lv_obj_t* homeDot = nullptr;
lv_obj_t* estimatedPill = nullptr;
lv_obj_t* noticeCard = nullptr;
lv_obj_t* noticeTitle = nullptr;

// Edge info (style guide, "Radarscherm"): the aircraft count top left (a
// moon at night) and the time top right, each centered in a 60 x 24 px box.
// The objects are only touched when their text or mode changes, so the
// screen stays still between updates.
lv_obj_t* countIcon = nullptr;
lv_obj_t* moonIcon = nullptr;
lv_obj_t* countLabel = nullptr;
lv_obj_t* timeLabel = nullptr;
char timeText[8] = "--:--";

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

int homeRingSize() { return estimated ? theme::kEstimatedHomeRingSize : theme::kHomeRingSize; }

// Normal: white dot with a 20 px ring in Accent. Location estimated: dot and a
// 46 px ring in Let op.
void updateHome() {
  if (homeRing == nullptr) return;
  const int size = homeRingSize();
  lv_obj_set_size(homeRing, size, size);
  lv_obj_align(homeRing, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_border_color(homeRing,
                                theme::color(estimated ? theme::kWarning : theme::kAccent), 0);
  lv_obj_set_style_bg_color(homeDot,
                            theme::color(estimated ? theme::kWarning : theme::kTextWhite), 0);
}

void createHome(lv_obj_t* parent) {
  homeRing = createCircle(parent, theme::kHomeRingSize);
  lv_obj_set_style_border_width(homeRing, theme::kHomeRingWidth, 0);
  lv_obj_set_style_border_opa(homeRing, LV_OPA_COVER, 0);

  homeDot = createCircle(parent, theme::kHomeDotSize);
  lv_obj_set_style_bg_opa(homeDot, LV_OPA_COVER, 0);
  updateHome();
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
    if (radarRingLabelVisible(i, radarEffectiveLabelMode(labelMode, estimated))) {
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
// Shows or hides the pill and the notice card.
void updateLocationNotice() {
  if (estimatedPill == nullptr) return;  // Not created yet
  ui::setHidden(estimatedPill, !estimated);
  ui::setText(noticeTitle, noticeTitleText);
  ui::setHidden(noticeCard, !radarShowsLocationNotice(estimated, noticeShownAtMs, lv_tick_get(),
                                                      radarShowsNoAircraft(hasData, shownCount)));
}

void noticeTick(lv_timer_t*) { updateLocationNotice(); }

void onPillClicked(lv_event_t*) {
  noticeShownAtMs = lv_tick_get();
  updateLocationNotice();
}

// The pin in the pill: the top of a circle with two lines down to the tip, and
// a dot in the middle, in Let op (16 x 16 px box).
void drawPin(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const lv_color_t color = theme::color(theme::kWarning);
  const int w = theme::kEstimatedPinLineWidth;
  const lv_point_t center = {static_cast<lv_coord_t>(area.x1 + 8),
                             static_cast<lv_coord_t>(area.y1 + 7)};
  constexpr int r = 5;  // Center line of the circle

  lv_draw_arc_dsc_t arc;
  lv_draw_arc_dsc_init(&arc);
  arc.color = color;
  arc.width = w;
  arc.rounded = 1;
  lv_draw_arc(ctx, &arc, &center, r + w / 2, 150, 30);

  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.color = color;
  line.width = w;
  line.round_start = 1;
  line.round_end = 1;
  const lv_point_t tip = {center.x, static_cast<lv_coord_t>(area.y1 + 15)};
  const lv_point_t left = {static_cast<lv_coord_t>(center.x - 4),
                           static_cast<lv_coord_t>(center.y + 3)};
  const lv_point_t right = {static_cast<lv_coord_t>(center.x + 4),
                            static_cast<lv_coord_t>(center.y + 3)};
  lv_draw_line(ctx, &line, &left, &tip);
  lv_draw_line(ctx, &line, &right, &tip);

  lv_draw_rect_dsc_t dot;
  lv_draw_rect_dsc_init(&dot);
  dot.bg_color = color;
  dot.bg_opa = LV_OPA_COVER;
  dot.radius = LV_RADIUS_CIRCLE;
  const lv_area_t d = {static_cast<lv_coord_t>(center.x - 1), static_cast<lv_coord_t>(center.y - 1),
                       static_cast<lv_coord_t>(center.x + 1), static_cast<lv_coord_t>(center.y + 1)};
  lv_draw_rect(ctx, &dot, &d);
}

// The "Locatie geschat" pill at the place of "40 km" and the notice card
// under the home point (design artboard 7e). Both start hidden.
void createLocationEstimated(lv_obj_t* parent) {
  estimatedPill = lv_obj_create(parent);
  lv_obj_remove_style_all(estimatedPill);
  lv_obj_set_size(estimatedPill, LV_SIZE_CONTENT, theme::kEstimatedPillHeight);
  lv_obj_set_style_pad_hor(estimatedPill, theme::kEstimatedPillPadX, 0);
  lv_obj_set_style_radius(estimatedPill, theme::kEstimatedPillHeight / 2, 0);
  lv_obj_set_style_bg_color(estimatedPill, theme::color(theme::kWarningSurface), 0);
  lv_obj_set_style_bg_opa(estimatedPill, LV_OPA_COVER, 0);
  lv_obj_set_flex_flow(estimatedPill, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(estimatedPill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(estimatedPill, theme::kEstimatedPillGap, 0);
  lv_obj_align(estimatedPill, LV_ALIGN_TOP_MID, 0, theme::kEstimatedPillTopY);
  // A tap shows the notice again; swipes still bubble up to the screen.
  lv_obj_add_flag(estimatedPill, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(estimatedPill, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_clear_flag(estimatedPill, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(estimatedPill, onPillClicked, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_flag(estimatedPill, LV_OBJ_FLAG_HIDDEN);

  lv_obj_t* pin = lv_obj_create(estimatedPill);
  lv_obj_remove_style_all(pin);
  lv_obj_set_size(pin, theme::kEstimatedPinSize, theme::kEstimatedPinSize);
  lv_obj_add_event_cb(pin, drawPin, LV_EVENT_DRAW_MAIN, nullptr);
  passTouches(pin);

  lv_obj_t* text = lv_label_create(estimatedPill);
  lv_obj_set_style_text_font(text, theme::kFontSmall, 0);
  lv_obj_set_style_text_color(text, theme::color(theme::kWarning), 0);
  lv_label_set_text(text, "Locatie geschat");
  passTouches(text);

  noticeCard = lv_obj_create(parent);
  lv_obj_remove_style_all(noticeCard);
  lv_obj_set_size(noticeCard, theme::kEstimatedNoticeWidth, LV_SIZE_CONTENT);
  lv_obj_set_pos(noticeCard, theme::kEstimatedNoticeX, theme::kEstimatedNoticeY);
  lv_obj_set_style_pad_hor(noticeCard, theme::kEstimatedNoticePadX, 0);
  lv_obj_set_style_pad_ver(noticeCard, theme::kEstimatedNoticePadY, 0);
  lv_obj_set_style_radius(noticeCard, theme::kPanelRadius, 0);
  lv_obj_set_style_bg_color(noticeCard, theme::color(theme::kSurface), 0);
  lv_obj_set_style_bg_opa(noticeCard, LV_OPA_COVER, 0);
  lv_obj_set_flex_flow(noticeCard, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(noticeCard, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(noticeCard, theme::kEstimatedNoticeGap, 0);
  passTouches(noticeCard);
  lv_obj_add_flag(noticeCard, LV_OBJ_FLAG_HIDDEN);

  const int textWidth = theme::kEstimatedNoticeWidth - 2 * theme::kEstimatedNoticePadX;
  noticeTitle = lv_label_create(noticeCard);
  lv_obj_set_width(noticeTitle, textWidth);
  lv_obj_set_style_text_font(noticeTitle, theme::kFontButton, 0);
  lv_obj_set_style_text_color(noticeTitle, theme::color(theme::kTextWhite), 0);
  lv_obj_set_style_text_align(noticeTitle, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(noticeTitle, noticeTitleText);
  passTouches(noticeTitle);

  lv_obj_t* body = lv_label_create(noticeCard);
  lv_obj_set_width(body, textWidth);
  lv_obj_set_style_text_font(body, theme::kFontSmall, 0);
  lv_obj_set_style_text_color(body, theme::color(theme::kText2), 0);
  lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
  lv_label_set_text(body,
                    "Positie via internet, tot ca. 5 km nauwkeurig. "
                    "Pas de postcode aan op je telefoon.");
  passTouches(body);

  lv_timer_create(noticeTick, 250, nullptr);
  updateLocationNotice();
}

// Draws the moon: a disc with a smaller disc in the night background cut
// out at the top right, so a crescent stays at the bottom left.
void drawMoon(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_draw_ctx_t* ctx = lv_event_get_draw_ctx(e);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.radius = LV_RADIUS_CIRCLE;
  dsc.bg_opa = LV_OPA_COVER;
  dsc.bg_color = theme::color(theme::kNightMuted);
  const lv_area_t disc = {static_cast<lv_coord_t>(area.x1 + 1), static_cast<lv_coord_t>(area.y1 + 1),
                          static_cast<lv_coord_t>(area.x2 - 1), static_cast<lv_coord_t>(area.y2 - 1)};
  lv_draw_rect(ctx, &dsc, &disc);
  dsc.bg_color = theme::color(theme::kNightBackground);
  const lv_area_t cut = {static_cast<lv_coord_t>(disc.x1 + 5), static_cast<lv_coord_t>(disc.y1 - 4),
                         static_cast<lv_coord_t>(disc.x2 + 3), static_cast<lv_coord_t>(disc.y2 - 6)};
  lv_draw_rect(ctx, &dsc, &cut);
}

lv_obj_t* createCornerLabel(lv_obj_t* parent) {
  lv_obj_t* label = lv_label_create(parent);
  lv_obj_set_style_text_font(label, theme::kFontCorner, 0);
  lv_obj_set_style_text_color(label, theme::color(theme::kText2), 0);
  passTouches(label);
  return label;
}

void createEdgeInfo(lv_obj_t* parent) {
  countIcon = iconAircraftCreate(parent, theme::kIconSize, 0.0f, theme::color(theme::kText2));
  moonIcon = lv_obj_create(parent);
  lv_obj_remove_style_all(moonIcon);
  lv_obj_set_size(moonIcon, theme::kIconSize, theme::kIconSize);
  lv_obj_add_event_cb(moonIcon, drawMoon, LV_EVENT_DRAW_MAIN, nullptr);
  passTouches(moonIcon);
  lv_obj_add_flag(moonIcon, LV_OBJ_FLAG_HIDDEN);
  countLabel = createCornerLabel(parent);
  lv_label_set_text(countLabel, "");

  // The time is centered in its box with a fixed width, so a new minute only
  // redraws this small label.
  timeLabel = createCornerLabel(parent);
  lv_obj_set_width(timeLabel, theme::kCornerBoxWidth);
  lv_obj_set_style_text_align(timeLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(timeLabel, theme::kTimeBoxX,
                 radarCornerTop(theme::kCornerBoxY, theme::kCornerBoxHeight,
                                lv_font_get_line_height(theme::kFontCorner)));
  lv_label_set_text(timeLabel, timeText);
}

// Shows the count (or the moon) and the time for the current data and mode.
// Positions only change when the width of the count changes.
void updateEdgeInfo() {
  if (countLabel == nullptr) return;  // Not created yet
  const bool night = labelMode == RadarLabelMode::Night;
  ui::setHidden(countIcon, night);
  ui::setHidden(countLabel, night);
  ui::setHidden(moonIcon, !night);
  ui::setTextColor(timeLabel, theme::color(night ? theme::kNightText : theme::kText2));
  ui::setText(timeLabel, timeText);

  char buf[8];
  radarFormatCount(hasData || shownCount > 0, shownCount, buf, sizeof(buf));
  ui::setText(countLabel, buf);
  lv_point_t size;
  lv_txt_get_size(&size, night ? "" : buf, theme::kFontCorner, 0, 0, LV_COORD_MAX,
                  LV_TEXT_FLAG_NONE);
  const RadarCornerLayout layout = radarCornerLayout(theme::kCornerBoxWidth, theme::kIconSize,
                                                     theme::kIconGap, night ? 0 : size.x);
  const int iconY = radarCornerTop(theme::kCornerBoxY, theme::kCornerBoxHeight, theme::kIconSize);
  lv_obj_t* icon = night ? moonIcon : countIcon;
  lv_obj_set_pos(icon, theme::kCountBoxX + layout.iconX, iconY);
  lv_obj_set_pos(countLabel, theme::kCountBoxX + layout.textX,
                 radarCornerTop(theme::kCornerBoxY, theme::kCornerBoxHeight,
                                lv_font_get_line_height(theme::kFontCorner)));
}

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
  // Nor the "Locatie geschat" pill.
  RadarRect obstacles[kRadarRingCount + 2];
  int obstacleCount = radarRingLabelAreas(obstacles, kRadarRingCount);
  obstacles[obstacleCount++] = radarIconRect(theme::kCenter, theme::kCenter, homeRingSize());
  if (estimated && estimatedPill != nullptr) {
    lv_obj_clear_flag(estimatedPill, LV_OBJ_FLAG_HIDDEN);
    lv_obj_update_layout(estimatedPill);
    lv_area_t area;
    lv_obj_get_coords(estimatedPill, &area);
    obstacles[obstacleCount++] = {area.x1, area.y1, area.x2, area.y2};
  }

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
  updateEdgeInfo();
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
  createLocationEstimated(radarLayer(RadarLayer::EdgeInfo));
  createEdgeInfo(radarLayer(RadarLayer::EdgeInfo));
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
  updateEdgeInfo();
  updateLocationNotice();
}

void radarSetLocationEstimated(bool value, const char* title) {
  snprintf(noticeTitleText, sizeof(noticeTitleText), "%s", title != nullptr ? title : "");
  if (value != estimated) {
    estimated = value;
    noticeShownAtMs = lv_tick_get();
    updateHome();
    updateLabels();
    updateAircraft();  // The home ring is wider, callsigns keep clear of it
  }
  updateLocationNotice();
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

void radarSetClock(const ClockData& data) {
  clocklogic::formatTime(data, timeText, sizeof(timeText));
  if (timeLabel != nullptr) ui::setText(timeLabel, timeText);
}
