#pragma once

#include <lvgl.h>

#include "clock_logic.h"

// Clock screen (docs/design/schermen/klok.png): profile name, big time, date,
// a seconds arc along the edge and a button to the radar. A long press on
// the clock shows the PIN of the web page in place of the date for 30 s
// (issue #200), until the settings screen (#58) takes this over.

// Builds the clock inside `screen`. Called once by navInit().
void clockScreenCreate(lv_obj_t* screen);

// Shows new data. Cheap to call often: only parts that changed are redrawn.
void clockScreenUpdate(const ClockData& data);
