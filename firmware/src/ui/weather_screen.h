#pragma once

#include <lvgl.h>

#include "weather_logic.h"

// Weather screen (docs/design/schermen/weer.png): profile name, big icon and
// temperature, description, wind and rain chance, and a card with the forecast
// for the next four hours.

// Builds the screen inside `screen`. Called once by navInit().
void weatherScreenCreate(lv_obj_t* screen);

// Shows new data. Cheap to call often: only parts that changed are redrawn.
void weatherScreenUpdate(const WeatherScreenData& data);
