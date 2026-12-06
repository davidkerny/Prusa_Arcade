// PC stand-in for platform/xbuddy/touch.h: no touch screen.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct { uint16_t x, y; uint8_t id; } touch_point_t;
static inline int touch_poll(touch_point_t *pts, int max_pts) { (void)pts; (void)max_pts; return 0; }
