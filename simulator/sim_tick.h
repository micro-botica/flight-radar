#pragma once

// Millisecond tick for LVGL in the simulator (replaces Arduino millis()).

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

uint32_t sim_tick_ms(void);

#ifdef __cplusplus
}
#endif
