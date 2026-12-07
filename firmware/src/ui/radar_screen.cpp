#include "radar_screen.h"

#include "radar_logic.h"
#include "theme.h"

namespace {

static_assert(kRadarRingCount == theme::kRingCount, "ring count must match the theme");

constexpr int kLabelBoxWidth = 100;  // Wide enough for "80 km"

int rangeKm = kRadarDefaultRangeKm;
lv_obj_t* ringLabels[kRadarRingCount] = {};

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

void updateLabels() {
  char text[12];
  for (int i = 0; i < kRadarRingCount; i++) {
    if (ringLabels[i] == nullptr) continue;
    radarRingLabel(rangeKm, i, text, sizeof(text));
    lv_label_set_text(ringLabels[i], text);
  }
}

void createRingLabels(lv_obj_t* parent) {
  for (int i = 1; i < kRadarRingCount; i++) {  // Ring 0 has no label
    lv_obj_t* label = lv_label_create(parent);
    lv_obj_set_width(label, kLabelBoxWidth);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(label, theme::kFontSmall, 0);
    lv_obj_set_style_text_color(label, theme::color(theme::kMuted), 0);
    lv_obj_set_pos(label, theme::kRingLabelRightX - kLabelBoxWidth, theme::kRingLabelTopY[i]);
    passTouches(label);
    ringLabels[i] = label;
  }
  updateLabels();
}

}  // namespace

void radarCreate(lv_obj_t* screen) {
  for (int i = 0; i < kRadarRingCount; i++) {
    const bool outer = i == kRadarRingCount - 1;
    createRing(screen, theme::kRingRadius[i],
               outer ? theme::kRingWidthOuter : theme::kRingWidthInner, theme::kLineStrong);
  }
  createRingLabels(screen);
  createNorth(screen);
  createHome(screen);
}

void radarSetRange(int km) {
  rangeKm = km;
  updateLabels();
}
