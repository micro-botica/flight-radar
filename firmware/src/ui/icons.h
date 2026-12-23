#pragma once

#include <lvgl.h>

#include "../model/weather.h"

// Small vector icons drawn with LVGL primitives, so no image files or icon
// fonts are needed. Call them from an LV_EVENT_DRAW_MAIN handler with the
// draw context from lv_event_get_draw_ctx().

// Aircraft seen from above, `size` px long, centered on (cx, cy). Heading in
// degrees: 0 points up (north), 90 points right (east).
void iconDrawAircraft(lv_draw_ctx_t* ctx, lv_coord_t cx, lv_coord_t cy, lv_coord_t size,
                      float headingDeg, lv_color_t color);

// House outline, `size` px wide and high, top left at (x, y).
void iconDrawHome(lv_draw_ctx_t* ctx, lv_coord_t x, lv_coord_t y, lv_coord_t size,
                  lv_color_t color);

// Creates a transparent object of size x size px that draws the aircraft
// icon, for use in layouts. Not clickable, passes gestures to its parent.
lv_obj_t* iconAircraftCreate(lv_obj_t* parent, lv_coord_t size, float headingDeg,
                             lv_color_t color);

// Same for the house icon.
lv_obj_t* iconHomeCreate(lv_obj_t* parent, lv_coord_t size, lv_color_t color);

// Weather icon (sun, partly cloudy, cloudy or rain) in a size x size box, top
// left at (x, y).
void iconDrawWeather(lv_draw_ctx_t* ctx, lv_coord_t x, lv_coord_t y, lv_coord_t size,
                     WeatherIcon icon);

// Creates a transparent object of size x size px that draws a weather icon.
// Not clickable, passes gestures to its parent. Change it later with
// iconWeatherSet().
lv_obj_t* iconWeatherCreate(lv_obj_t* parent, lv_coord_t size, WeatherIcon icon);
void iconWeatherSet(lv_obj_t* obj, WeatherIcon icon);

// Wi-Fi symbol: three arcs and a dot, drawn in a size x size box.
//   Connecting: outer arc in Lijn sterk, the rest in Accent.
//   Off: everything in Fout, crossed out with a diagonal line.
enum class WifiIcon { Connecting, Off };

void iconDrawWifi(lv_draw_ctx_t* ctx, lv_coord_t x, lv_coord_t y, lv_coord_t size, WifiIcon icon);

// Creates a transparent object of size x size px that draws the Wi-Fi symbol.
lv_obj_t* iconWifiCreate(lv_obj_t* parent, lv_coord_t size, WifiIcon icon);
