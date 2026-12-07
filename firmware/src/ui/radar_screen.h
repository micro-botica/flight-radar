#pragma once

#include <lvgl.h>

// Radar screen background: four range rings with labels, the north indicator
// and the home point in the center (style guide, "Radarscherm").

// Draws the radar background on `screen`. Called once by navInit().
void radarCreate(lv_obj_t* screen);

// Sets the range in km (20, 40 or 80) and updates the ring labels. Safe to
// call before radarCreate(): the range is then used when the screen is built.
void radarSetRange(int rangeKm);
