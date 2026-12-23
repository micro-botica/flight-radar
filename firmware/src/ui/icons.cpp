#include "icons.h"

#include <math.h>

#include "theme.h"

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

// Weather icons are drawn in a box of `size` px. All positions below are
// fractions of that box.
struct Box {
  float x;
  float y;
  float size;
};

void fillCircle(lv_draw_ctx_t* ctx, const Box& b, float cx, float cy, float r, lv_color_t color) {
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = color;
  dsc.bg_opa = LV_OPA_COVER;
  dsc.radius = LV_RADIUS_CIRCLE;
  lv_area_t area;
  area.x1 = static_cast<lv_coord_t>(lroundf(b.x + (cx - r) * b.size));
  area.y1 = static_cast<lv_coord_t>(lroundf(b.y + (cy - r) * b.size));
  area.x2 = static_cast<lv_coord_t>(lroundf(b.x + (cx + r) * b.size)) - 1;
  area.y2 = static_cast<lv_coord_t>(lroundf(b.y + (cy + r) * b.size)) - 1;
  lv_draw_rect(ctx, &dsc, &area);
}

void fillPill(lv_draw_ctx_t* ctx, const Box& b, float x1, float y1, float x2, float y2,
              lv_color_t color) {
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = color;
  dsc.bg_opa = LV_OPA_COVER;
  dsc.radius = LV_RADIUS_CIRCLE;
  lv_area_t area;
  area.x1 = static_cast<lv_coord_t>(lroundf(b.x + x1 * b.size));
  area.y1 = static_cast<lv_coord_t>(lroundf(b.y + y1 * b.size));
  area.x2 = static_cast<lv_coord_t>(lroundf(b.x + x2 * b.size)) - 1;
  area.y2 = static_cast<lv_coord_t>(lroundf(b.y + y2 * b.size)) - 1;
  lv_draw_rect(ctx, &dsc, &area);
}

void drawCloud(lv_draw_ctx_t* ctx, const Box& b, lv_color_t color) {
  fillPill(ctx, b, 0.04f, 0.46f, 0.96f, 0.84f, color);
  fillCircle(ctx, b, 0.35f, 0.46f, 0.21f, color);
  fillCircle(ctx, b, 0.62f, 0.40f, 0.27f, color);
}

void drawSun(lv_draw_ctx_t* ctx, const Box& b, float cx, float cy, float r, lv_color_t color) {
  fillCircle(ctx, b, cx, cy, r, color);
  lv_draw_line_dsc_t dsc;
  lv_draw_line_dsc_init(&dsc);
  dsc.color = color;
  dsc.width = b.size >= 40 ? 3 : 2;
  dsc.round_start = 1;
  dsc.round_end = 1;
  for (int i = 0; i < 8; i++) {
    const float a = i * 45.0f * 3.14159265f / 180.0f;
    const float s = sinf(a);
    const float c = cosf(a);
    const float inner = r * 1.35f;
    const float outer = r * 1.75f;
    const lv_point_t p1 = {static_cast<lv_coord_t>(lroundf(b.x + (cx + inner * s) * b.size)),
                           static_cast<lv_coord_t>(lroundf(b.y + (cy - inner * c) * b.size))};
    const lv_point_t p2 = {static_cast<lv_coord_t>(lroundf(b.x + (cx + outer * s) * b.size)),
                           static_cast<lv_coord_t>(lroundf(b.y + (cy - outer * c) * b.size))};
    lv_draw_line(ctx, &dsc, &p1, &p2);
  }
}

void drawRain(lv_draw_ctx_t* ctx, const Box& b, lv_color_t color) {
  lv_draw_line_dsc_t dsc;
  lv_draw_line_dsc_init(&dsc);
  dsc.color = color;
  dsc.width = b.size >= 40 ? 3 : 2;
  dsc.round_start = 1;
  dsc.round_end = 1;
  const float xs[3] = {0.28f, 0.5f, 0.72f};
  for (int i = 0; i < 3; i++) {
    const float shift = i == 1 ? 0.04f : 0.0f;  // Middle drop a bit lower
    const lv_point_t p1 = {static_cast<lv_coord_t>(lroundf(b.x + (xs[i] + 0.04f) * b.size)),
                           static_cast<lv_coord_t>(lroundf(b.y + (0.78f + shift) * b.size))};
    const lv_point_t p2 = {static_cast<lv_coord_t>(lroundf(b.x + (xs[i] - 0.02f) * b.size)),
                           static_cast<lv_coord_t>(lroundf(b.y + (0.94f + shift) * b.size))};
    lv_draw_line(ctx, &dsc, &p1, &p2);
  }
}

constexpr uint32_t kCloudLight = 0xDDE3EA;  // Cloud next to the sun
constexpr uint32_t kCloudGrey = 0x9AA6B4;   // Plain cloud
constexpr uint32_t kCloudDark = 0x8190A2;   // Rain cloud
constexpr uint32_t kSunColor = 0xFFC94A;
constexpr uint32_t kRainColor = 0x3FC8FF;

void onDrawWeather(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const WeatherIcon icon =
      static_cast<WeatherIcon>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(obj)));
  iconDrawWeather(lv_event_get_draw_ctx(e), area.x1, area.y1, lv_area_get_width(&area), icon);
}

void onDrawWifi(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target(e);
  lv_area_t area;
  lv_obj_get_coords(obj, &area);
  const WifiIcon icon =
      static_cast<WifiIcon>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(obj)));
  iconDrawWifi(lv_event_get_draw_ctx(e), area.x1, area.y1, lv_area_get_width(&area), icon);
}

}  // namespace

void iconDrawWeather(lv_draw_ctx_t* ctx, lv_coord_t x, lv_coord_t y, lv_coord_t size,
                     WeatherIcon icon) {
  const Box full = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(size)};
  switch (icon) {
    case WeatherIcon::Sun:
      drawSun(ctx, full, 0.5f, 0.5f, 0.22f, lv_color_hex(kSunColor));
      break;
    case WeatherIcon::PartlyCloudy: {
      drawSun(ctx, full, 0.64f, 0.34f, 0.17f, lv_color_hex(kSunColor));
      const Box cloud = {full.x, full.y + 0.2f * full.size, full.size * 0.8f};
      drawCloud(ctx, cloud, lv_color_hex(kCloudLight));
      break;
    }
    case WeatherIcon::Cloudy: {
      const Box cloud = {full.x, full.y + 0.05f * full.size, full.size};
      drawCloud(ctx, cloud, lv_color_hex(kCloudGrey));
      break;
    }
    case WeatherIcon::Rain: {
      const Box cloud = {full.x, full.y - 0.08f * full.size, full.size};
      drawCloud(ctx, cloud, lv_color_hex(kCloudDark));
      drawRain(ctx, full, lv_color_hex(kRainColor));
      break;
    }
  }
}

lv_obj_t* iconWeatherCreate(lv_obj_t* parent, lv_coord_t size, WeatherIcon icon) {
  lv_obj_t* obj = createIconObj(parent, size, lv_color_hex(0xFFFFFF));
  lv_obj_set_user_data(obj, reinterpret_cast<void*>(static_cast<intptr_t>(icon)));
  lv_obj_add_event_cb(obj, onDrawWeather, LV_EVENT_DRAW_MAIN, nullptr);
  return obj;
}

void iconWeatherSet(lv_obj_t* obj, WeatherIcon icon) {
  const void* current = lv_obj_get_user_data(obj);
  const void* wanted = reinterpret_cast<void*>(static_cast<intptr_t>(icon));
  if (current == wanted) return;
  lv_obj_set_user_data(obj, const_cast<void*>(wanted));
  lv_obj_invalidate(obj);
}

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

// The Wi-Fi symbol is designed on a 24 x 24 grid: arcs with a radius of 14,
// 9.5 and 5 around the dot at (12, 19.3), each 86 degrees wide, 2 units thick.
void iconDrawWifi(lv_draw_ctx_t* ctx, lv_coord_t x, lv_coord_t y, lv_coord_t size,
                  WifiIcon icon) {
  const float unit = size / 24.0f;
  const bool off = icon == WifiIcon::Off;
  const lv_color_t main = theme::color(off ? theme::kError : theme::kAccent);
  const lv_color_t outer = off ? main : theme::color(theme::kLineStrong);
  const lv_coord_t width = static_cast<lv_coord_t>(lroundf(2.0f * unit));
  const lv_point_t center = {static_cast<lv_coord_t>(lroundf(x + 12.0f * unit)),
                             static_cast<lv_coord_t>(lroundf(y + 19.3f * unit))};

  lv_draw_arc_dsc_t arc;
  lv_draw_arc_dsc_init(&arc);
  arc.width = width;
  arc.rounded = 1;
  const float radii[3] = {14.0f, 9.5f, 5.0f};
  for (int i = 0; i < 3; i++) {
    arc.color = i == 0 ? outer : main;
    // LVGL takes the outer radius; the line grows inward.
    const uint16_t r = static_cast<uint16_t>(lroundf(radii[i] * unit + width / 2.0f));
    lv_draw_arc(ctx, &arc, &center, r, 227, 313);
  }

  lv_draw_rect_dsc_t dot;
  lv_draw_rect_dsc_init(&dot);
  dot.bg_color = main;
  dot.bg_opa = LV_OPA_COVER;
  dot.radius = LV_RADIUS_CIRCLE;
  const lv_coord_t dotR = static_cast<lv_coord_t>(lroundf(1.3f * unit));
  const lv_area_t dotArea = {static_cast<lv_coord_t>(center.x - dotR),
                             static_cast<lv_coord_t>(center.y - dotR),
                             static_cast<lv_coord_t>(center.x + dotR),
                             static_cast<lv_coord_t>(center.y + dotR)};
  lv_draw_rect(ctx, &dot, &dotArea);

  if (!off) return;
  // Slash from top left to bottom right, with a gap in the background color
  // so it stands free of the arcs.
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.round_start = 1;
  line.round_end = 1;
  const lv_point_t a = {static_cast<lv_coord_t>(lroundf(x + 3.0f * unit)),
                        static_cast<lv_coord_t>(lroundf(y + 3.0f * unit))};
  const lv_point_t b = {static_cast<lv_coord_t>(lroundf(x + 21.0f * unit)),
                        static_cast<lv_coord_t>(lroundf(y + 21.0f * unit))};
  line.color = theme::color(theme::kBackground);
  line.width = static_cast<lv_coord_t>(lroundf(4.5f * unit));
  lv_draw_line(ctx, &line, &a, &b);
  line.color = main;
  line.width = width;
  lv_draw_line(ctx, &line, &a, &b);
}

lv_obj_t* iconWifiCreate(lv_obj_t* parent, lv_coord_t size, WifiIcon icon) {
  lv_obj_t* obj = createIconObj(parent, size, lv_color_hex(0xFFFFFF));
  lv_obj_set_user_data(obj, reinterpret_cast<void*>(static_cast<intptr_t>(icon)));
  lv_obj_add_event_cb(obj, onDrawWifi, LV_EVENT_DRAW_MAIN, nullptr);
  return obj;
}
