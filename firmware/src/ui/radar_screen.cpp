#include "radar_screen.h"

#include <string.h>

#include "icons.h"
#include "radar_logic.h"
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

// Which aircraft had a callsign in the last update, and on which side, so
// callsigns stay put while the aircraft move (see radarPlaceAircraft()).
struct LabelMemory {
  char icao[sizeof(Aircraft::icao)];
  bool left;
};
LabelMemory lastLabels[kRadarMaxLabels] = {};
int lastLabelCount = 0;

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

void hide(lv_obj_t* obj) { lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN); }

void show(lv_obj_t* obj) { lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN); }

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

  static RadarBlip blips[kRadarMaxAircraft];
  const int n = radarPlaceAircraft(aircraft, aircraftCount, rangeKm,
                                   night ? kRadarMaxLabelsNight : kRadarMaxLabels, night,
                                   widths, lv_font_get_line_height(font), obstacles,
                                   obstacleCount, hints, blips, kRadarMaxAircraft);
  lastLabelCount = 0;
  for (int i = 0; i < n && lastLabelCount < kRadarMaxLabels; i++) {
    if (!blips[i].labeled) continue;
    LabelMemory& m = lastLabels[lastLabelCount++];
    memcpy(m.icao, aircraft[blips[i].index].icao, sizeof(m.icao));
    m.left = blips[i].labelLeft;
  }

  int labelsUsed = 0;
  const int half = theme::kMinTouchSize / 2;
  for (int i = 0; i < kRadarMaxAircraft; i++) {
    lv_obj_t* obj = icons[i];
    if (i >= n) {
      hide(obj);
      continue;
    }
    const RadarBlip& b = blips[i];
    const Aircraft& a = aircraft[b.index];
    IconState& state = iconStates[i];
    state.headingDeg = static_cast<float>(a.trackDeg);
    state.color = theme::aircraftColor(a, night);
    state.size = b.iconSize;
    lv_obj_set_pos(obj, b.x - half, b.y - half);
    lv_obj_invalidate(obj);  // Heading, color or size may have changed
    show(obj);

    if (b.labeled && labelsUsed < kRadarMaxLabels) {
      lv_obj_t* label = callsigns[labelsUsed++];
      lv_label_set_text(label, a.callsign);
      lv_obj_set_style_text_color(label, theme::color(night ? theme::kNightText : theme::kText),
                                  0);
      lv_obj_set_pos(label, b.label.x1, b.label.y1);
      show(label);
    }
  }
  for (int i = labelsUsed; i < kRadarMaxLabels; i++) hide(callsigns[i]);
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
  createRingLabels(radarLayer(RadarLayer::RingLabels));
  createNorth(radarLayer(RadarLayer::EdgeInfo));
  createAircraftPool();
  updateAircraft();
}

lv_obj_t* radarLayer(RadarLayer layer) { return layers[static_cast<int>(layer)]; }

void radarSetRange(int km) {
  rangeKm = km;
  updateLabels();
  updateAircraft();
}

void radarSetLabelMode(RadarLabelMode mode) {
  labelMode = mode;
  updateLabels();
  updateAircraft();
}

void radarSetAircraft(const Aircraft* list, int count) {
  aircraftCount = count < 0 ? 0 : (count > kRadarMaxAircraft ? kRadarMaxAircraft : count);
  for (int i = 0; i < aircraftCount; i++) aircraft[i] = list[i];
  updateAircraft();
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
