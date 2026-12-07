#include "icons.h"

#include <math.h>

namespace {

struct Vec {
  float x;
  float y;
};

// Aircraft outline in units of its length, pointing up, centered on (0, 0).
// LVGL fills convex polygons reliably, so the shape is three convex parts.
constexpr Vec kFuselage[] = {{0.0f, -0.5f}, {0.08f, -0.4f}, {0.08f, 0.36f},
                             {-0.08f, 0.36f}, {-0.08f, -0.4f}};
constexpr Vec kWings[] = {{-0.08f, -0.12f}, {0.08f, -0.12f}, {0.5f, 0.1f},
                          {0.5f, 0.2f},     {-0.5f, 0.2f},   {-0.5f, 0.1f}};
constexpr Vec kTail[] = {{-0.06f, 0.26f}, {0.06f, 0.26f}, {0.22f, 0.42f},
                         {0.22f, 0.5f},   {-0.22f, 0.5f}, {-0.22f, 0.42f}};

template <size_t N>
void fillPart(lv_draw_ctx_t* ctx, const lv_draw_rect_dsc_t& dsc, const Vec (&part)[N],
              float cx, float cy, float size, float sinH, float cosH) {
  lv_point_t points[N];
  for (size_t i = 0; i < N; i++) {
    const float x = part[i].x * size;
    const float y = part[i].y * size;
    points[i].x = static_cast<lv_coord_t>(lroundf(cx + x * cosH - y * sinH));
    points[i].y = static_cast<lv_coord_t>(lroundf(cy + x * sinH + y * cosH));
  }
  lv_draw_polygon(ctx, &dsc, points, N);
}

void drawLine(lv_draw_ctx_t* ctx, const lv_draw_line_dsc_t& dsc, lv_coord_t x1, lv_coord_t y1,
              lv_coord_t x2, lv_coord_t y2) {
  const lv_point_t a = {x1, y1};
  const lv_point_t b = {x2, y2};
  lv_draw_line(ctx, &dsc, &a, &b);
}

// The icon objects keep their color in the text color style and the heading
// (aircraft only) in the user data.
void onDrawAircraft(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const float heading = static_cast<float>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(obj)));
  iconDrawAircraft(lv_event_get_draw_ctx(e), (area.x1 + area.x2 + 1) / 2,
                   (area.y1 + area.y2 + 1) / 2, lv_area_get_width(&area), heading,
                   lv_obj_get_style_text_color(obj, LV_PART_MAIN));
}

void onDrawHome(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  iconDrawHome(lv_event_get_draw_ctx(e), area.x1, area.y1, lv_area_get_width(&area),
               lv_obj_get_style_text_color(obj, LV_PART_MAIN));
}

lv_obj_t* createIconObj(lv_obj_t* parent, lv_coord_t size, lv_color_t color) {
  lv_obj_t* obj = lv_obj_create(parent);
  lv_obj_remove_style_all(obj);
  lv_obj_set_size(obj, size, size);
  lv_obj_set_style_text_color(obj, color, 0);
  lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
  return obj;
}

}  // namespace

void iconDrawAircraft(lv_draw_ctx_t* ctx, lv_coord_t cx, lv_coord_t cy, lv_coord_t size,
                      float headingDeg, lv_color_t color) {
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = color;
  dsc.bg_opa = LV_OPA_COVER;
  const float rad = headingDeg * 3.14159265f / 180.0f;
  const float s = sinf(rad);
  const float c = cosf(rad);
  fillPart(ctx, dsc, kWings, cx, cy, size, s, c);
  fillPart(ctx, dsc, kTail, cx, cy, size, s, c);
  fillPart(ctx, dsc, kFuselage, cx, cy, size, s, c);
}

void iconDrawHome(lv_draw_ctx_t* ctx, lv_coord_t x, lv_coord_t y, lv_coord_t size,
                  lv_color_t color) {
  lv_draw_line_dsc_t dsc;
  lv_draw_line_dsc_init(&dsc);
  dsc.color = color;
  dsc.width = 2;
  dsc.round_start = 1;
  dsc.round_end = 1;
  // Whole pixels, mirrored around a center pixel, so both roof slopes are
  // exactly 45 degrees and equally long (fractions rounded unevenly).
  const lv_coord_t cx = x + size / 2;
  const lv_coord_t roof = size / 2 - 2;  // Half width of the roof
  const lv_coord_t wall = roof - 2;      // Half width of the walls
  const lv_coord_t top = y + 1;
  const lv_coord_t eaves = top + roof;
  const lv_coord_t bottom = y + size - 2;
  // Roof
  drawLine(ctx, dsc, cx - roof, eaves, cx, top);
  drawLine(ctx, dsc, cx, top, cx + roof, eaves);
  // Walls and floor
  drawLine(ctx, dsc, cx - wall, eaves - 1, cx - wall, bottom);
  drawLine(ctx, dsc, cx - wall, bottom, cx + wall, bottom);
  drawLine(ctx, dsc, cx + wall, bottom, cx + wall, eaves - 1);
}

lv_obj_t* iconAircraftCreate(lv_obj_t* parent, lv_coord_t size, float headingDeg,
                             lv_color_t color) {
  lv_obj_t* obj = createIconObj(parent, size, color);
  lv_obj_set_user_data(obj, reinterpret_cast<void*>(static_cast<intptr_t>(lroundf(headingDeg))));
  lv_obj_add_event_cb(obj, onDrawAircraft, LV_EVENT_DRAW_MAIN, nullptr);
  return obj;
}

lv_obj_t* iconHomeCreate(lv_obj_t* parent, lv_coord_t size, lv_color_t color) {
  lv_obj_t* obj = createIconObj(parent, size, color);
  lv_obj_add_event_cb(obj, onDrawHome, LV_EVENT_DRAW_MAIN, nullptr);
  return obj;
}
