// LVGL configuration for the simulator.
//
// Uses the firmware configuration so the preview matches the board, and only
// replaces the tick source (the firmware uses Arduino millis()).

#include "../firmware/include/lv_conf.h"

#undef LV_TICK_CUSTOM_INCLUDE
#undef LV_TICK_CUSTOM_SYS_TIME_EXPR
#define LV_TICK_CUSTOM_INCLUDE "sim_tick.h"
#define LV_TICK_CUSTOM_SYS_TIME_EXPR (sim_tick_ms())
